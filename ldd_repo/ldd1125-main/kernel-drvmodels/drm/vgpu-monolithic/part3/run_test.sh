#!/bin/bash
# Part 3: Simple Display Pipe -- Automated Test with Feature Demonstration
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
    sudo rmmod vgpu_pipe 2>/dev/null || true
    sudo rmmod vgpu_hw_platform 2>/dev/null || true
    log_info "All modules unloaded"
}
trap cleanup EXIT

echo "============================================"
echo " Part 3: Simple Display Pipe & Mode Setting"
echo " NEW CONCEPT: drm_simple_display_pipe_init() -- CRTC + plane + encoder"
echo "              drm_vblank_init() + IRQ handler for vblank"
echo "              DRM_GEM_SHMEM_DRIVER_OPS for dumb buffers"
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
sudo insmod vgpu_pipe.ko
sleep 0.3
log_info "Modules loaded"
echo ""

# --- Step 3: Basic Checks ---
echo "--- Basic Checks ---"

# Check DRM device exists
CARD=""
for card in /dev/dri/card*; do
    [ -e "$card" ] || continue
    DRIVER=$(cat "/sys/class/drm/$(basename "$card")/device/driver/name" 2>/dev/null || echo "unknown")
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

# --- Step 4: Run Modeset Test ---
echo "--- Test Output ---"
set +e
sudo ./test_modeset 2>&1
TEST_RC=$?
set -e
if [ $TEST_RC -eq 0 ]; then
    log_pass "test_modeset completed successfully"
else
    log_fail "test_modeset failed (exit $TEST_RC)"
fi
echo ""

# --- Step 5: Feature Demonstration ---
echo -e "${CYAN}=== Feature Demonstration: Simple Display Pipe & Mode Setting ===${NC}"
echo ""

# Show connectors
echo "  -- Connectors (via sysfs) --"
for conn_dir in /sys/class/drm/card*-*; do
    [ -d "$conn_dir" ] || continue
    CARD_BASE=$(basename "$conn_dir")
    case "$CARD_BASE" in
        *Virtual*|*virtual*)
            STATUS=$(cat "$conn_dir/status" 2>/dev/null || echo "unknown")
            echo "  $CARD_BASE: status=$STATUS"
            if [ -f "$conn_dir/modes" ]; then
                echo "  Modes:"
                sed 's/^/    /' "$conn_dir/modes" 2>/dev/null
            fi
            ;;
    esac
done
echo ""

# Try modetest if available
if command -v modetest >/dev/null 2>&1 && [ -n "$CARD" ]; then
    CARD_NUM=$(echo "$CARD" | grep -o '[0-9]*$')

    echo "  -- modetest: Connectors --"
    modetest -M vgpu -c 2>/dev/null | head -30 || log_info "modetest -c failed (non-fatal)"
    echo ""

    echo "  -- modetest: Planes --"
    modetest -M vgpu -p 2>/dev/null | head -20 || log_info "modetest -p failed (non-fatal)"
    echo ""

    echo "  -- modetest: CRTCs --"
    modetest -M vgpu -r 2>/dev/null | head -20 || log_info "modetest -r failed (non-fatal)"
    echo ""
else
    log_info "modetest not available -- install libdrm-tests for full demo"
    echo ""
fi

# --- Step 6: Kernel Log ---
echo "--- Kernel Log (filtered) ---"
sudo dmesg | grep -iE "vgpu|drm" | tail -20
echo ""

echo "  -- Display enable/disable messages --"
if sudo dmesg | grep -q "display enabled"; then
    log_pass "Found 'display enabled' in dmesg"
else
    log_info "No 'display enabled' in dmesg (may depend on test ordering)"
fi
if sudo dmesg | grep -q "display disabled"; then
    log_pass "Found 'display disabled' in dmesg"
else
    log_info "No 'display disabled' in dmesg (may depend on test ordering)"
fi
echo ""

# --- Summary ---
echo "============================================"
echo " Results: $PASS passed, $FAIL failed (of $TOTAL)"
if [ $FAIL -eq 0 ]; then echo -e " ${GREEN}ALL TESTS PASSED${NC}"; else echo -e " ${RED}SOME TESTS FAILED${NC}"; fi
echo "============================================"
exit $FAIL
