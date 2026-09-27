#!/bin/bash
# Part 4: GEM Buffer Management (shmem) -- Automated Test with Feature Demo
# Usage: sudo ./run_test.sh
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

PASS=0; FAIL=0; TOTAL=0
RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'; CYAN='\033[0;36m'; NC='\033[0m'
log_pass() { PASS=$((PASS + 1)); TOTAL=$((TOTAL + 1)); echo -e "  ${GREEN}PASS${NC}: $1"; }
log_fail() { FAIL=$((FAIL + 1)); TOTAL=$((TOTAL + 1)); echo -e "  ${RED}FAIL${NC}: $1"; }
log_info() { echo -e "  ${YELLOW}INFO${NC}: $1"; }

cleanup() {
    echo ""
    echo "--- Cleanup ---"
    # fbdev emulation may cause desktop to hold /dev/dri/card open;
    # modules may not unload if in use -- that's expected
    sudo rmmod vgpu_gem 2>/dev/null && log_info "vgpu_gem unloaded" || log_info "vgpu_gem in use (fbdev held by desktop -- normal)"
    sudo rmmod vgpu_hw_platform 2>/dev/null && log_info "vgpu_hw_platform unloaded" || log_info "vgpu_hw_platform in use"
}
trap cleanup EXIT

echo "============================================"
echo " Part 4: GEM Buffer Management (shmem)"
echo " NEW CONCEPT: DRM_IOCTL_MODE_CREATE_DUMB -- allocate GEM shmem buffers"
echo "              DRM_IOCTL_MODE_MAP_DUMB -- get mmap offset for buffer"
echo "              mmap() -- map buffer into userspace for CPU access"
echo "              DRM_IOCTL_GEM_CLOSE -- release GEM handle"
echo "============================================"
echo ""

# --- Step 1: Build ---
echo "--- Build ---"
make -C ../hw -s 2>&1 | tail -1
make -s 2>&1 | tail -1
log_info "Build complete"
echo ""

# --- Step 2: Load Modules ---
echo "--- Load Modules ---"
sudo dmesg --clear 2>/dev/null || true
sudo rmmod vgpu_gem 2>/dev/null || true
sudo rmmod vgpu_hw_platform 2>/dev/null || true
sleep 0.2
sudo insmod ../hw/vgpu_hw_platform.ko
sudo insmod vgpu_gem.ko
sleep 0.3
log_info "Modules loaded"
echo ""

# --- Step 3: Basic Checks ---
echo "--- Basic Checks ---"

CARD=""
for card in /dev/dri/card*; do
    [ -e "$card" ] || continue
    DRIVER=$(basename "$(readlink "/sys/class/drm/$(basename "$card")/device/driver" 2>/dev/null)" 2>/dev/null || echo "unknown")
    if [ "$DRIVER" = "vgpu" ]; then
        CARD="$card"
        break
    fi
done

if [ -n "$CARD" ]; then
    log_pass "DRM device found: $CARD (driver: vgpu)"
else
    log_fail "VGPU DRM device not found in /dev/dri/"
fi
echo ""

# --- Step 4: Run GEM Test ---
echo "--- Test Output ---"
set +e
sudo ./test_gem 2>&1
TEST_RC=$?
set -e
if [ $TEST_RC -eq 0 ]; then
    log_pass "test_gem completed successfully"
else
    log_fail "test_gem failed (exit $TEST_RC)"
fi
echo ""

# --- Step 5: Feature Demonstration ---
echo -e "${CYAN}=== Feature Demonstration: GEM Buffer Management ===${NC}"
echo ""

# Show GEM shmem info from debugfs
echo "  -- GEM Objects (debugfs) --"
if [ -f /sys/kernel/debug/dri/*/gem_info 2>/dev/null ]; then
    for f in /sys/kernel/debug/dri/*/gem_info; do
        echo "  $f:"
        sudo head -20 "$f" 2>/dev/null | sed 's/^/    /'
    done
else
    log_info "GEM debugfs not accessible (mount debugfs or check permissions)"
fi
echo ""

# Show memory info
echo "  -- DRM Memory Info --"
for f in /sys/kernel/debug/dri/*/name; do
    [ -f "$f" ] || continue
    DRV=$(sudo cat "$f" 2>/dev/null)
    case "$DRV" in
        *vgpu*)
            DIR=$(dirname "$f")
            echo "  DRM dir: $DIR"
            echo "  Files:"
            sudo ls "$DIR" 2>/dev/null | sed 's/^/    /'
            ;;
    esac
done
echo ""

# Show dumb buffer capability
if [ -n "$CARD" ]; then
    echo "  -- Driver Capabilities --"
    CARD_NUM=$(echo "$CARD" | grep -o '[0-9]*$')
    if [ -f "/sys/class/drm/card${CARD_NUM}/device/driver/name" ]; then
        echo "    Driver: $(cat /sys/class/drm/card${CARD_NUM}/device/driver/name)"
    fi
    echo ""
fi

# --- Step 6: Kernel Log ---
echo "--- Kernel Log (filtered) ---"
sudo dmesg | grep -iE "vgpu|drm|gem" | tail -15
echo ""

# --- Summary ---
echo "============================================"
echo " Results: $PASS passed, $FAIL failed (of $TOTAL)"
if [ $FAIL -eq 0 ]; then echo -e " ${GREEN}ALL TESTS PASSED${NC}"; else echo -e " ${RED}SOME TESTS FAILED${NC}"; fi
echo "============================================"
exit $FAIL
