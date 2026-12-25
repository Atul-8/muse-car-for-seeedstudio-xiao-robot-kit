#!/usr/bin/env bash
set -euo pipefail

SRC="${1:?usage: tools-xiao/build.sh <firmware-root> [task-name]}"
TASK="${2:-build}"

# SDK token fragment: one sdkconfig line, CONFIG_GADGET_SDK_TOKEN="mgst_...",
# kept outside the repo (see esp32/AGENTS.md, Build). MUSE_SDK_TOKEN_FRAGMENT
# names another file; the default lives in WSL next to the build tree. The token value
# never belongs in this script, in git, or in any log.
TOKEN_FRAGMENT="${MUSE_SDK_TOKEN_FRAGMENT:-$HOME/muse-secrets/sdkconfig.sdk_token}"

mkdir -p ~/logs
rsync -a --delete "${SRC}/" ~/proj-wsl/firmware-muse/
find ~/proj-wsl/firmware-muse/esp32/tools ~/proj-wsl/firmware-muse/xplat -name '*.sh' -exec chmod +x {} +

# Add the token as the last SDKCONFIG_DEFAULTS entry (last overlay file, last line
# wins). NOTE: `idf.py -DSDKCONFIG_DEFAULTS=...` would NOT reach the build here:
# car-app/CMakeLists.txt sets SDKCONFIG_DEFAULTS as a plain variable, which shadows
# the -D cache entry (verified: the cache entry is written but the configured
# sdkconfig keeps CONFIG_GADGET_SDK_TOKEN=""). So append the fragment to the
# WSL-side copy of car-app/sdkconfig.defaults — the last overlay the CMakeLists
# lists, so both existing overlays (esp32/sdkconfig.defaults, then this one) stay
# in the list untouched. rsync --delete re-copies the file every run, so the token
# never lands in the repo.
if [ -s "$TOKEN_FRAGMENT" ]; then
    cat "$TOKEN_FRAGMENT" >> ~/proj-wsl/firmware-muse/car-app/sdkconfig.defaults
    chmod go= ~/proj-wsl/firmware-muse/car-app/sdkconfig.defaults
    echo ">> SDK token fragment: $TOKEN_FRAGMENT"
else
    echo "WARN: SDK token fragment not found at $TOKEN_FRAGMENT; building without token (pairing will fail)"
fi

cd ~/proj-wsl/firmware-muse/car-app
. ~/esp/v6.1.1/esp-idf/export.sh
export IDF_TARGET=esp32s3

set +e
idf.py build 2>&1 | tee ~/logs/${TASK}.build.log
BUILD_RC=${PIPESTATUS[0]}
set -e

# Belt and braces: the IDF build never prints sdkconfig values, but redact the
# log if one ever appears (same pattern as esp32/tools/board.sh's mask()).
if grep -q 'mgst_' ~/logs/${TASK}.build.log 2>/dev/null; then
    sed -i 's/mgst_[A-Za-z0-9_-]*/mgst_<redacted>/g' ~/logs/${TASK}.build.log
    echo "NOTE: redacted mgst_* token strings from ~/logs/${TASK}.build.log"
fi

echo "BUILD EXIT ${BUILD_RC}"
exit ${BUILD_RC}
