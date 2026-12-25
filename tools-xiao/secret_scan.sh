#!/bin/sh
# Secret self-check for this repository (run any time, e.g. before publishing).
#
#   tools-xiao/secret_scan.sh
#
# Prints one hit count per pattern. PASS = every strict count is 0.
# Upstream vendored test fixtures (fake tokens / sample MACs / test vectors
# published inside the vendored Muse Gadgets SDK) are allowlisted below and
# reported as an informational line, not as a failure.
#
# Exit code: 0 = clean, 1 = hits found (they are listed with file:line).

cd "$(dirname "$0")/.." || exit 1

total=0

# check <name> <ERE pattern> [allow ERE applied to grep output lines]
check() {
    name=$1
    pattern=$2
    allow=$3
    if [ -n "$allow" ]; then
        hits=$(grep -rInE --exclude=secret_scan.sh "$pattern" . 2>/dev/null | grep -vE "$allow" | wc -l | tr -d ' ')
    else
        hits=$(grep -rInE --exclude=secret_scan.sh "$pattern" . 2>/dev/null | wc -l | tr -d ' ')
    fi
    printf '%-46s %s\n' "$name" "$hits"
    if [ "$hits" != "0" ]; then
        grep -rInE --exclude=secret_scan.sh "$pattern" . 2>/dev/null | { [ -n "$allow" ] && grep -vE "$allow" || cat; } | head -10
        total=$((total + hits))
    fi
}

# Real Muse SDK tokens (placeholder forms mgst_<...> / mgst_... never match).
check 'mgst_* SDK token'            'mgst_[A-Za-z0-9]{10,}'             'mgst_FAKE|mgst_([A-Za-z0-9])\1{9,}'
# Generic platform credentials; allowlisted: upstream protocol test vectors.
check 'ghp_/sk-/eyJ/AKIA tokens'    'ghp_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9]{20,}|eyJ[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}' '^\./protocols/test-vectors/'
# Lab hotspot SSID that appeared in field logs. Its literal is deliberately NOT
# stored here (or anywhere else in the repo): pass it in at scan time, e.g.
#   SCAN_TEST_SSID='<YOUR_TEST_SSID>' tools-xiao/secret_scan.sh
# Left unset, the check reports itself as skipped and adds no hits.
if [ -n "${SCAN_TEST_SSID:-}" ]; then
    check 'lab hotspot SSID (SCAN_TEST_SSID)' "$SCAN_TEST_SSID"
else
    printf '%-46s %s\n' 'lab hotspot SSID (SCAN_TEST_SSID)' 'skipped (SCAN_TEST_SSID unset)'
fi
# Weak Wi-Fi password literal (word-bounded; "0123456789" alphabets never match).
check 'password literal 12345678'   '\b12345678\b'                      '^\./(esp32|xplat|protocols)/'
# Internal gateway IPs from the lab machine.
check 'lab LLM gateway IP'          '192\.168\.1\.190'
check 'WSL host IP'                 '172\.30\.32\.1'
# Machine-specific paths / usernames (generic patterns only: no literal username).
check 'Windows user path'           'C:\\\\Users\\\\'
check '/home/<user> path'           '/home/[a-z][a-z0-9_-]*'             '^\./(esp32|xplat|protocols)/'
check 'internal workspace path'     '_00AE_PROJECR'
# MAC addresses; allowlisted: sample MACs inside vendored SDK code/tests.
check 'MAC address'                 '([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}' '^\./(esp32|xplat|protocols)/'

printf '%-46s %s\n' 'INFO: MAC samples in vendored dirs (kept)' \
    "$(grep -rIinE '([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}' ./esp32 ./xplat ./protocols 2>/dev/null | wc -l | tr -d ' ')"

if [ "$total" -eq 0 ]; then
    echo "PASS: 0 secret hits"
    exit 0
else
    echo "FAIL: $total secret hit(s)"
    exit 1
fi
