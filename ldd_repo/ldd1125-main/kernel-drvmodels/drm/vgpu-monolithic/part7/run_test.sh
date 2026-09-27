#!/bin/bash
# Part 7: EDID & Connector Detection -- Automated Test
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
    sudo rmmod vgpu_edid 2>/dev/null && log_info "vgpu_edid unloaded" || log_info "vgpu_edid not loaded"
    sudo rmmod vgpu_hw_platform 2>/dev/null && log_info "vgpu_hw_platform unloaded" || log_info "vgpu_hw_platform not loaded"
}
trap cleanup EXIT

echo "============================================"
echo " Part 7: EDID & Connector Detection"
echo " NEW CONCEPT: Reading EDID from hardware"
echo "              Connector .detect callback"
echo "              drm_add_edid_modes() for mode enumeration"
echo "              VGA connector type (real output)"
echo "============================================"
echo ""

# --- Build ---
echo "--- Build ---"
make -C ../hw -s 2>&1 | tail -1
make -s 2>&1 | tail -1
log_info "Build complete"
echo ""

# --- Load ---
echo "--- Load Modules ---"
sudo dmesg --clear 2>/dev/null || true
# Unload any previously loaded vgpu driver variants
for mod in vgpu_color vgpu_prime vgpu_planes vgpu_atomic vgpu_fbdev vgpu_fb vgpu_gem vgpu_pipe vgpu_conn vgpu_edid vgpu; do
    sudo rmmod "$mod" 2>/dev/null || true
done
sudo rmmod vgpu_hw_platform 2>/dev/null || true
sleep 0.2
sudo insmod ../hw/vgpu_hw_platform.ko
sudo insmod vgpu_edid.ko
sleep 0.3
log_info "Modules loaded"
echo ""

# --- Basic Checks ---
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

# Check connector type via sysfs
CONN_TYPE=""
for conn_dir in /sys/class/drm/card*-VGA-*; do
    [ -d "$conn_dir" ] || continue
    CONN_TYPE="VGA"
    log_pass "VGA connector found: $(basename "$conn_dir")"
    break
done
if [ -z "$CONN_TYPE" ]; then
    log_info "VGA connector not found in sysfs (will verify in test)"
fi
echo ""

# --- Test ---
echo "--- Test Output ---"
set +e
sudo ./test_edid 2>&1
TEST_RC=$?
set -e
if [ $TEST_RC -eq 0 ]; then
    log_pass "test_edid completed successfully"
else
    log_fail "test_edid failed (exit $TEST_RC)"
fi
echo ""

# --- Feature Demo ---
echo -e "${CYAN}=== Feature Demonstration: EDID & Connector Detection ===${NC}"
echo ""

# Show connector info from debugfs
if [ -d "/sys/kernel/debug/dri" ]; then
    for dir in /sys/kernel/debug/dri/*/; do
        NAME=$(sudo cat "$dir/name" 2>/dev/null || echo "")
        case "$NAME" in
            *vgpu*)
                echo "  -- Connector Info (debugfs) --"
                sudo cat "$dir/state" 2>/dev/null | grep -A5 "connector" | head -10 | sed 's/^/    /'
                echo ""
                ;;
        esac
    done
fi

# Try modetest to show connectors and modes
if command -v modetest >/dev/null 2>&1; then
    echo "  -- modetest: Connectors & Modes --"
    modetest -M vgpu -c 2>/dev/null | head -30 | sed 's/^/    /' || log_info "modetest not available"
    echo ""
fi

# --- Kernel Log ---
echo "--- Kernel Log (filtered) ---"
sudo dmesg | grep -iE "vgpu|edid|connector|detect" | tail -15
echo ""

# --- Summary ---
echo "============================================"
echo " Results: $PASS passed, $FAIL failed (of $TOTAL)"
if [ $FAIL -eq 0 ]; then echo -e " ${GREEN}ALL TESTS PASSED${NC}"; else echo -e " ${RED}SOME TESTS FAILED${NC}"; fi
echo "============================================"
exit $FAIL
