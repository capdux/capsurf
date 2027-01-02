#!/usr/bin/env bash
set -euo pipefail

# Quickstart examples for CapSurf CLI (`capsurf`) and multi-tab daemon (`capsurf-lite`).
#
# Usage:
#   ./examples/cli_quickstart.sh [URL]
#
# Environment overrides:
#   CAPSURF_BIN=./bin/capsurf
#   CAPSURF_LITE_BIN=./bin/capsurf-lite
#   SOCKET_PATH=/tmp/capsurf.sock

CAPSURF_BIN="${CAPSURF_BIN:-./bin/capsurf}"
CAPSURF_LITE_BIN="${CAPSURF_LITE_BIN:-./bin/capsurf-lite}"
TARGET_URL="${1:-https://example.com}"
SOCKET_PATH="${SOCKET_PATH:-/tmp/capsurf.sock}"
OUT_PNG="${OUT_PNG:-./capsurf_example.png}"

echo "=== 1. Dump rendered page as Markdown ==="
"${CAPSURF_BIN}" fetch "${TARGET_URL}" --dump markdown

echo
echo "=== 2. Capture PNG screenshot -> ${OUT_PNG} ==="
"${CAPSURF_BIN}" fetch "${TARGET_URL}" --dump screenshot -o "${OUT_PNG}"

echo
echo "=== 3. Evaluate JavaScript expression ==="
"${CAPSURF_BIN}" fetch "${TARGET_URL}" --eval "document.title"

echo
echo "=== 4. Start capsurf-lite multi-tab CSIP v2 daemon ==="
cat <<EOF
Run the following command to launch the lightweight multi-tab daemon:

  ${CAPSURF_LITE_BIN} --daemon \\
    --socket ${SOCKET_PATH} \\
    --max-tabs 64 \\
    --tab-mem-mb 64 \\
    --tab-timeout-ms 30000

Supported flags on capsurf-lite:
  --daemon                  Run as a persistent multi-tab Unix-socket daemon
  --socket <path>           Unix domain socket path (omit for stdio fd 0/1 mode)
  --max-tabs <N>            Maximum concurrent tabs (default: 16; e.g. 64)
  --tab-mem-mb <MB>         Per-tab arena memory budget in MiB (default: 25; e.g. 64)
  --tab-timeout-ms <ms>     Per-tab idle/operation timeout in ms (default: 30000)
  --viewport <WxH>          Default viewport size (default: 1280x720)
EOF
