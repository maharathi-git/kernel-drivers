#!/bin/bash
# Part 2: Mode Configuration + Connector -- Automated Test with Feature Demonstration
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
    sudo rmmod vgpu_conn 2>/dev/null || true
    sudo rmmod vgpu_hw_platform 2>/dev/null || true
    log_info "All modules unloaded"
}
trap cleanup EXIT

echo "============================================"
echo " Part 2: Mode Configuration + Connector"
echo " NEW CONCEPT: Mode config subsystem and display connector with simulated modes"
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
sudo rmmod vgpu 2>/dev/null || true
sudo rmmod vgpu_conn 2>/dev/null || true
sudo rmmod vgpu_hw_platform 2>/dev/null || true
sudo insmod ../hw/vgpu_hw_platform.ko
sudo insmod vgpu_conn.ko
sleep 0.3
log_info "Modules loaded"
echo ""

# --- Step 3: Run Test ---
echo "--- Test Output ---"
set +e
sudo ./test_modes 2>&1
TEST_RC=$?
set -e
if [ $TEST_RC -eq 0 ]; then log_pass "test_modes exited successfully"; else log_fail "test_modes failed (exit $TEST_RC)"; fi
echo ""

# --- Step 4: Feature Demonstration ---
echo -e "${CYAN}=== Feature Demonstration: Mode Configuration & Display Connector ===${NC}"
echo ""

# Show connector info with modetest if available
if command -v modetest &>/dev/null; then
    echo "  -- modetest -M vgpu -c (connectors) --"
    modetest -M vgpu -c 2>&1 || log_info "modetest -c failed (non-fatal)"
    echo ""

    echo "  -- modetest -M vgpu -m (modes) --"
    modetest -M vgpu -m 2>&1 || log_info "modetest -m failed (non-fatal)"
    echo ""
else
    log_info "modetest not found (install libdrm-tests for richer output)"
    echo ""
fi

# Show sysfs connector info
echo "  -- sysfs connector info --"
for dir in /sys/class/drm/card*-*; do
    [ -d "$dir" ] || continue
    CARD_BASE=$(basename "$(dirname "$(readlink -f "$dir/device/driver")")" 2>/dev/null || echo "")
    DRIVER=$(cat "$dir/device/driver/name" 2>/dev/null || echo "unknown")
    if [ "$DRIVER" = "vgpu" ]; then
        echo "    $(basename "$dir"):"
        echo "      status:  $(cat "$dir/status" 2>/dev/null || echo "N/A")"
        echo "      enabled: $(cat "$dir/enabled" 2>/dev/null || echo "N/A")"
        echo "      modes:   $(cat "$dir/modes" 2>/dev/null || echo "N/A")"
    fi
done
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
