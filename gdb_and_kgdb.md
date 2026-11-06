

GNU Debuuger (GDB)
 - enbale the gdb in menuconfig

 - on device enter into gdb menu with process id and executable compiled with debug info enabled
 - and use gdb commands to start the prgram
 -  break inserts break point at specified location/line/function....
 - inspect the stack backtrace with bt
 - inspect the stack frame
 - inspect the cpu regs
 - for multithreaded programs use - set follow-fork-mode child
 								  - set detach-on-fork off

 - to analyze coredumps enable coredumps in kernel menu, write the coredump pattern to fs

 Kernel GDB
 - enable KGDB in kernel menuconfig, for some arch FPU should be enabled
 - under kernel hacking
 	-- CONFIG_MAGIC_SYSRQ=y
 	-- CONFIG_KGDB=y
 	-- CONFIG_KGDB_SERIAL_CONSOLE=y
 	-- CONFIG_KGDB_KDB=yl
 	-- CONFIG_KDB_KEYBOARD=y
 	-- CONFIG_FRAME_POINTER=y (for some arch optional)
 	-- CONFIG_DEBUG_INFO=y
 	-- CONFIG_KALLSYMS=y
 	-- CONFIG_KALLSYMS_ALL=y

 		bt          # backtrace of current task
		bta         # backtrace of all tasks
		ps          # process list
		md <addr>   # memory dump
		rd          # registers
		go          # continue execution
		reboot      # force reboot
		sr <cmd>    # run a SysRq command from inside KDB
		help        # list everything


 ==> 	#echo 1 > /proc/sys/kernel/sysrq (enable all features)
	 	#echo ttyS0 > /sys/module/kgdboc/parameters/kgdboc
	 	#echo g > /proc/sysrq-trigger	(soft entry)

with CRYPTO_ALG_ASYNC
root@WiZM:~# insmod /etc/crypto-hw-eip93.ko 
[  493.953239] alg: No test for authenc(hmac(md5),cbc(des)) (authenc(hmac(md5-eip93),cbc(des-eip93)))
[  493.965545] alg: No test for authenc(hmac(md5),cbc(des3_ede)) (authenc(hmac(md5-eip93),cbc(des3_ede-eip93)))
[  494.009047] alg: No test for authenc(hmac(md5),cbc(aes)) (authenc(hmac(md5-eip93), cbc(aes-eip93)))
[  494.009732] alg: No test for authenc(hmac(sha224),cbc(aes)) (authenc(hmac(sha224-eip93),cbc(aes-eip93)))
[  494.030754] alg: No test for authenc(hmac(md5),rfc3686(ctr(aes))) (authenc(hmac(md5-eip93),rfc3686(ctr(aes-eip93))))
[  494.050053] alg: No test for authenc(hmac(sha224),rfc3686(ctr(aes))) (authenc(hmac(sha224-eip93),rfc3686(ctr(aes-eip93))))
[  494.073099] inside-secure-eip93 1e004000.crypto: EIP93:3:0:1,PE(0xfe007:0x41710041)
root@WiZM:~# [  497.110588] alg: aead: authenc(hmac(sha1-eip93),cbc(aes-eip93)) setkey failed on test vector 0; expected_error=0, actual1
[  497.123572] alg: self-tests for authenc(hmac(sha1),cbc(aes)) using authenc(hmac(sha1-eip93),cbc(aes-eip93)) failed (rc=-2)
[  497.249546] alg: aead: authenc(hmac(sha224-eip93),cbc(des3_ede-eip93)) setkey failed on test vector 0; expected_error=0, actual_error1
[  497.274338] alg: self-tests for authenc(hmac(sha224),cbc(des3_ede)) using authenc(hmac(sha224-eip93),cbc(des3_ede-eip93)) failed (rc=)
[  497.440775] alg: aead: authenc(hmac(sha256-eip93),cbc(des3_ede-eip93)) setkey failed on test vector 0; expected_error=0, actual_error1
[  497.466783] alg: self-tests for authenc(hmac(sha256),cbc(des3_ede)) using authenc(hmac(sha256-eip93),cbc(des3_ede-eip93)) failed (rc=)
[  497.485160] alg: aead: authenc(hmac(sha256-eip93),cbc(aes-eip93)) setkey failed on test vector 0; expected_error=0, actual_error=-2, 1
[  497.511074] alg: self-tests for authenc(hmac(sha256),cbc(aes)) using authenc(hmac(sha256-eip93),cbc(aes-eip93)) failed (rc=-2)
[  497.550835] alg: aead: authenc(hmac(sha256-eip93),cbc(des-eip93)) setkey failed on test vector 0; expected_error=0, actual_error=-2, 1
[  497.575457] alg: self-tests for authenc(hmac(sha256),cbc(des)) using authenc(hmac(sha256-eip93),cbc(des-eip93)) failed (rc=-2)
[  497.604348] alg: aead: authenc(hmac(sha1-eip93),cbc(des3_ede-eip93)) setkey failed on test vector 0; expected_error=0, actual_error=-1
[  497.629622] alg: self-tests for authenc(hmac(sha1),cbc(des3_ede)) using authenc(hmac(sha1-eip93),cbc(des3_ede-eip93)) failed (rc=-2)
[  497.640315] alg: aead: authenc(hmac(sha1-eip93),cbc(des-eip93)) setkey failed on test vector 0; expected_error=0, actual_error=-2, fl1
[  497.657258] alg: aead: authenc(hmac(sha224-eip93),cbc(des-eip93)) setkey failed on test vector 0; expected_error=0, actual_error=-2, 1
[  497.665622] alg: self-tests for authenc(hmac(sha1),cbc(des)) using authenc(hmac(sha1-eip93),cbc(des-eip93)) failed (rc=-2)
[  497.678693] alg: self-tests for authenc(hmac(sha224),cbc(des)) using authenc(hmac(sha224-eip93),cbc(des-eip93)) failed (rc=-2)
[  498.004148] alg: ahash: hmac(sha224-eip93) setkey failed on test vector 0; expected_error=0, actual_error=-2, flags=0x1
[  498.026776] alg: self-tests for hmac(sha224) using hmac(sha224-eip93) failed (rc=-2)
[  498.280500] alg: ahash: hmac(md5-eip93) setkey failed on test vector 0; expected_error=0, actual_error=-2, flags=0x1
[  498.299704] alg: self-tests for hmac(md5) using hmac(md5-eip93) failed (rc=-2)
[  498.328448] alg: ahash: hmac(sha256-eip93) setkey failed on test vector 0; expected_error=0, actual_error=-2, flags=0x1
[  498.346830] alg: self-tests for hmac(sha256) using hmac(sha256-eip93) failed (rc=-2)
[  498.392393] alg: ahash: hmac(sha1-eip93) setkey failed on test vector 0; expected_error=0, actual_error=-2, flags=0x1
root@WiZM:~# 



without CRYPTO_ALG_ASYNC
root@WiZM:~# insmod /etc/crypto-hw-eip93.ko 
[   66.983529] alg: No test for authenc(hmac(md5),cbc(des)) (authenc(hmac(md5-eip93),cbc(des-eip93)))
[   67.067028] alg: No test for authenc(hmac(md5),cbc(des3_ede)) (authenc(hmac(md5-eip93),cbc(des3_ede-eip93)))
[   67.107237] alg: No test for authenc(hmac(md5),cbc(aes)) (authenc(hmac(md5-eip93), cbc(aes-eip93)))
[   67.176554] alg: No test for authenc(hmac(sha224),cbc(aes)) (authenc(hmac(sha224-eip93),cbc(aes-eip93)))
[   67.197601] alg: No test for authenc(hmac(md5),rfc3686(ctr(aes))) (authenc(hmac(md5-eip93),rfc3686(ctr(aes-eip93))))
[   67.285901] alg: No test for authenc(hmac(sha224),rfc3686(ctr(aes))) (authenc(hmac(sha224-eip93),rfc3686(ctr(aes-eip93))))
[   67.763609] inside-secure-eip93 1e004000.crypto: EIP93:3:0:1,PE(0xfe007:0x41710041)
root@WiZM:~#
