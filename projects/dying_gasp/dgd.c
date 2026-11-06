// SPDX-License-Identifier: GPL-2.0
/*
 * dgd -- dying gasp listener.
 *
 * Blocks on the driver's sysfs attribute. When the power-loss line
 * asserts, dispatches an SNMP trap and an SMS, in that order, as fast as
 * the process can be made to move.
 *
 * Build:
 *   mipsel-openwrt-linux-gnu-gcc -O2 -o dgd dgd.c -lsms -lsnmptrap
 *
 * THE BUDGET
 * ----------
 * Measured hold-up on the 60W PoE variant is ~150ms from line assert to
 * rail collapse. Everything below exists to spend as little of that as
 * possible before the modem and the NIC have the data.
 *
 * Kernel-side latency (hardirq -> threaded handler -> sysfs_notify ->
 * this process waking) totals well under 1ms. It is not the problem.
 * The things that WILL eat your budget, in descending order:
 *
 *   fork()/exec()          tens of ms      <- never do this here
 *   page fault on a cold   ~ms each        <- mlockall + prefault
 *     page or lazy symbol
 *   library init, socket   ~ms to 10s ms   <- done at startup, not now
 *     open, modem probe
 *   being preempted        unbounded       <- SCHED_FIFO
 *   stdio / syslog         ~ms, can malloc <- deferred past the sends
 *
 * So: every resource is acquired at startup, the event path contains no
 * allocation, no I/O other than the two library calls, and no logging
 * until after both have returned.
 *
 * ORDERING
 * --------
 * SNMP first, then SMS. Both leave over the cellular modem -- it is the
 * only WAN interface -- but they take different bearers: SMS rides NAS
 * signalling, the trap rides the data bearer. They are not serialised
 * behind each other at the radio.
 *
 * The trap is a sendto() on an already-connected socket, returning in
 * tens of microseconds. Doing it first costs the SMS nothing measurable
 * and gets the trap queued before the slow path starts.
 *
 * THE REAL RISK IS NOT IN THIS FILE
 * ---------------------------------
 * If the modem is in RRC_IDLE when power drops, getting anything out
 * needs RRC connection setup plus a service request: 50-200ms, which is
 * the whole budget. A unit that has been idle in the field will be in
 * exactly that state. Test it -- leave the box idle for ten minutes,
 * then cut power, and compare against cutting power right after traffic.
 * If idle fails, the fix is keeping the radio warm, which is a product
 * decision about power and data cost, not something this process can
 * solve.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>

/* ------------------------------------------------------------------ */
/* Event dispatch -- provided by your libraries                        */
/* ------------------------------------------------------------------ */
/*
 * Replace these declarations with the real headers.
 *
 * The contract that matters for this process:
 *   *_init()  may be slow, may allocate, may open sockets and ttys.
 *             Called once at startup.
 *   *_send_*() must do as little as possible. Socket already open,
 *             payload already built, ideally one syscall.
 *
 * If your SMS library opens the modem lazily on first send, fix that --
 * move it into init. A lazy open on the event path can cost more than
 * the entire rest of the budget.
 */
extern int dg_snmp_init(void);
extern int dg_snmp_send_trap(const char *event);
extern int dg_sms_init(void);
extern int dg_sms_send_event(const char *event);

/* Weak stubs so this compiles and runs standalone for bench testing.
 * Drop them once you link the real libraries.
 */
__attribute__((weak)) int dg_snmp_init(void) { return 0; }
__attribute__((weak)) int dg_snmp_send_trap(const char *e) { (void)e; return 0; }
__attribute__((weak)) int dg_sms_init(void) { return 0; }
__attribute__((weak)) int dg_sms_send_event(const char *e) { (void)e; return 0; }

/* ------------------------------------------------------------------ */

#define DG_STATE	"/sys/devices/platform/dying-gasp/state"
#define DG_PRIO		80		/* SCHED_FIFO priority */
#define PREFAULT_BYTES	(256 * 1024)

/* Duplicate trap sends. See on_power_loss() for why. */
#define DG_TRAP_COPIES	3

#define EV_POWER_LOSS	"POWER_LOSS"
#define EV_POWER_OK	"POWER_RESTORED"

/* Results captured on the event path, logged afterwards. Logging during
 * the dispatch would itself cost milliseconds.
 */
static struct {
	struct timespec	t_wake;
	struct timespec	t_snmp;
	struct timespec	t_sms;
	int		rc_snmp;
	int		rc_sms;
} ev;

static volatile sig_atomic_t running = 1;

static void on_signal(int sig)
{
	(void)sig;
	running = 0;
}

/* ------------------------------------------------------------------ */
/* Startup hardening                                                   */
/* ------------------------------------------------------------------ */

/*
 * Lock every page we have and every page we will get. A major fault on
 * the event path means a flash read, which on this board is comparable
 * to the entire kernel-side latency budget.
 */
static void lock_memory(void)
{
	if (mlockall(MCL_CURRENT | MCL_FUTURE) < 0)
		fprintf(stderr, "dgd: mlockall failed: %s (continuing)\n",
			strerror(errno));
}

/*
 * Touch stack we are going to use later so it is already mapped and
 * locked. Without this the first deep call on the event path faults.
 */
static void prefault_stack(void)
{
	char scratch[PREFAULT_BYTES];

	memset(scratch, 0, sizeof(scratch));

	/* Defeat the optimiser without doing anything. */
	__asm__ __volatile__("" :: "r"(scratch) : "memory");
}

/*
 * Real-time priority so that when poll() returns we run immediately
 * rather than waiting behind whatever else is runnable. Without this a
 * busy CPU can delay the dispatch by a full scheduling quantum.
 */
static void go_realtime(void)
{
	struct sched_param sp = { .sched_priority = DG_PRIO };

	if (sched_setscheduler(0, SCHED_FIFO, &sp) < 0)
		fprintf(stderr, "dgd: SCHED_FIFO failed: %s (continuing)\n",
			strerror(errno));
}

/* ------------------------------------------------------------------ */
/* sysfs                                                               */
/* ------------------------------------------------------------------ */

static int read_state(int fd)
{
	char buf[16];
	ssize_t n;

	/* sysfs attributes must be re-seeked before every read or they
	 * return EOF forever after the first one.
	 */
	if (lseek(fd, 0, SEEK_SET) < 0)
		return -1;

	n = read(fd, buf, sizeof(buf) - 1);
	if (n <= 0)
		return -1;

	buf[n] = '\0';

	return atoi(buf);
}

/* ------------------------------------------------------------------ */
/* The event path -- keep this as short as it looks                    */
/* ------------------------------------------------------------------ */

static void on_power_loss(void)
{
	clock_gettime(CLOCK_MONOTONIC, &ev.t_wake);

	/*
	 * Cheap and bounded: sendto() on an already-connected socket.
	 *
	 * Sent several times deliberately. This is UDP, with no
	 * retransmission, over a cellular link that is about to lose power,
	 * from a device that will not be alive to notice the failure. Each
	 * extra copy costs tens of microseconds against a 150ms budget --
	 * nothing -- and meaningfully improves the odds that one arrives.
	 * The NMS will see duplicates; deduplicate there, not here.
	 */
	for (int i = 0; i < DG_TRAP_COPIES; i++)
		ev.rc_snmp = dg_snmp_send_trap(EV_POWER_LOSS);

	clock_gettime(CLOCK_MONOTONIC, &ev.t_snmp);

	/* Expensive downstream: hand it to the modem and let the radio
	 * use whatever time remains.
	 */
	ev.rc_sms = dg_sms_send_event(EV_POWER_LOSS);
	clock_gettime(CLOCK_MONOTONIC, &ev.t_sms);

	/* Everything past this point is best-effort. If the rails drop
	 * mid-printf nothing of value is lost.
	 */
}

static long ms_between(const struct timespec *a, const struct timespec *b)
{
	return (b->tv_sec - a->tv_sec) * 1000 +
	       (b->tv_nsec - a->tv_nsec) / 1000000;
}

static void log_event(void)
{
	fprintf(stderr,
		"dgd: POWER LOSS  snmp=%d (+%ldms)  sms=%d (+%ldms)\n",
		ev.rc_snmp, ms_between(&ev.t_wake, &ev.t_snmp),
		ev.rc_sms, ms_between(&ev.t_wake, &ev.t_sms));
	fflush(stderr);
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
	const char *path = (argc > 1) ? argv[1] : DG_STATE;
	struct pollfd pfd;
	int fd, state, prev;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	/* Order matters: bring up the slow things first, then harden, then
	 * open the trigger. Nothing below this point should be able to
	 * allocate or block on the event path.
	 */
	if (dg_snmp_init() < 0)
		fprintf(stderr, "dgd: snmp init failed (continuing)\n");

	if (dg_sms_init() < 0)
		fprintf(stderr, "dgd: sms init failed (continuing)\n");

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "dgd: cannot open %s: %s\n",
			path, strerror(errno));
		fprintf(stderr, "dgd: is the dying-gasp module loaded?\n");
		return 1;
	}

	prev = read_state(fd);
	if (prev < 0) {
		fprintf(stderr, "dgd: cannot read %s\n", path);
		close(fd);
		return 1;
	}

	/* Warm the dispatch path: resolve lazy PLT symbols now rather than
	 * taking the relocation cost on the first real event. Harmless
	 * because the libraries see a distinct event string.
	 *
	 * If your libraries cannot tolerate a probe call, drop this and
	 * link with -Wl,-z,now instead so everything binds at load time.
	 */
	dg_snmp_send_trap("DGD_SELFTEST");

	lock_memory();
	prefault_stack();
	go_realtime();

	fprintf(stderr, "dgd: armed, line %s\n",
		prev ? "ALREADY ASSERTED" : "clear");
	fflush(stderr);

	pfd.fd = fd;
	pfd.events = POLLPRI | POLLERR;

	while (running) {
		int ret = poll(&pfd, 1, -1);

		if (ret < 0) {
			if (errno == EINTR)
				continue;
			fprintf(stderr, "dgd: poll: %s\n", strerror(errno));
			break;
		}

		state = read_state(fd);
		if (state < 0)
			continue;

		/* The driver already filters to state changes; this guards
		 * against a spurious wakeup double-firing the dispatch.
		 */
		if (state == prev)
			continue;

		prev = state;

		if (state) {
			on_power_loss();
			log_event();
		} else {
			/* Not time critical -- the board is alive again. */
			dg_snmp_send_trap(EV_POWER_OK);
			dg_sms_send_event(EV_POWER_OK);
			fprintf(stderr, "dgd: power restored\n");
			fflush(stderr);
		}
	}

	close(fd);

	return 0;
}