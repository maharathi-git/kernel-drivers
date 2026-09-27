#!/bin/bash
# Part 10: Full Integration (Capstone) -- Automated Test with Feature Demonstration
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
    sudo rmmod vgpu_full 2>/dev/null || true
    sudo rmmod vgpu_hw_platform 2>/dev/null || true
    log_info "All modules unloaded"
}
trap cleanup EXIT

echo "============================================"
echo " Part 10: Full Integration (Capstone)"
echo " VGPU-2000 Monolithic DRM Driver -- All Features Combined"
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
sudo insmod ../hw/vgpu_hw_platform.ko
sudo insmod vgpu_full.ko
sleep 0.5
log_info "Modules loaded"
echo ""

# --- Step 3: Run Integration Test ---
echo "--- Integration Test Output ---"
set +e
sudo ./test_integration 2>&1
TEST_RC=$?
set -e
if [ $TEST_RC -eq 0 ]; then log_pass "test_integration exited successfully"; else log_fail "test_integration failed (exit $TEST_RC)"; fi
echo ""

# --- Step 4: Feature Demonstration ---
echo -e "${CYAN}=== Feature Demonstration: Full Integration ===${NC}"
echo ""

# Show DRM device nodes
echo "  -- /dev/dri/ listing --"
ls -la /dev/dri/ 2>&1 || log_info "/dev/dri/ not found"
echo ""

# Show driver info per card
for card in /dev/dri/card*; do
    [ -e "$card" ] || continue
    DRIVER=$(cat "/sys/class/drm/$(basename "$card")/device/driver/name" 2>/dev/null || echo "unknown")
    log_info "$card -> driver: $DRIVER"
done
echo ""

# Show fbdev info
echo "  -- Fbdev Devices (/proc/fb) --"
if [ -f /proc/fb ]; then
    cat /proc/fb
    echo ""
else
    log_info "/proc/fb not available"
fi

# Show connector info from debugfs
echo "  -- Connector Info (debugfs) --"
for conn_dir in /sys/kernel/debug/dri/*/; do
    [ -d "$conn_dir" ] || continue
    CARD=$(basename "$conn_dir")
    # Check if this is our vgpu device
    for conn_file in "${conn_dir}"VGA-*; do
        if [ -f "$conn_file" ]; then
            echo "  $CARD/$(basename "$conn_file"):"
            head -20 "$conn_file" 2>/dev/null | sed 's/^/    /'
            echo ""
        fi
    done
done

# Show plane info from debugfs
echo "  -- Plane Info (debugfs) --"
for plane_dir in /sys/kernel/debug/dri/*/; do
    [ -d "$plane_dir" ] || continue
    if [ -f "${plane_dir}state" ]; then
        CARD=$(basename "$plane_dir")
        echo "  $CARD/state (planes section):"
        grep -A5 "plane\[" "${plane_dir}state" 2>/dev/null | head -20 | sed 's/^/    /' || true
        echo ""
    fi
done

# Show gamma LUT state
echo "  -- Gamma LUT State --"
for crtc_dir in /sys/kernel/debug/dri/*/crtc-*/; do
    if [ -d "$crtc_dir" ]; then
        echo "  $(basename "$(dirname "$crtc_dir")")/$(basename "$crtc_dir"):"
        if [ -f "${crtc_dir}gamma_size" ]; then
            echo "    gamma_size: $(cat "${crtc_dir}gamma_size" 2>/dev/null || echo 'N/A')"
        fi
    fi
done 2>/dev/null
echo ""

# --- Step 5: Kernel Log ---
echo "--- Kernel Log (filtered) ---"
sudo dmesg | grep -iE "vgpu|drm" | tail -20
echo ""

# --- Summary ---
echo "============================================"
echo " Results: $PASS passed, $FAIL failed (of $TOTAL)"
if [ $FAIL -eq 0 ]; then echo -e " ${GREEN}ALL TESTS PASSED${NC}"; else echo -e " ${RED}SOME TESTS FAILED${NC}"; fi
echo "============================================"
exit $FAIL
