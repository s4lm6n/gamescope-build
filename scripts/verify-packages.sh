#!/usr/bin/env bash
# Run only inside the CI container, never on the phone.
set -euo pipefail
[[ ${GITHUB_ACTIONS:-} == true && $(dpkg --print-architecture) == arm64 ]]
cd "${1:?artifact directory required}"
shopt -s nullglob
main=(gamescope-upstream_*_arm64.deb)
wsi=(gamescope-upstream-wsi_*_arm64.deb)
tools=(gamescope-upstream-tools_*_arm64.deb)
for group in main wsi tools; do
    declare -n debs="$group"
    [[ ${#debs[@]} == 1 ]]
    [[ $(dpkg-deb -f "${debs[0]}" Architecture) == arm64 ]]
    dpkg-deb -I "${debs[0]}"
    dpkg-deb -c "${debs[0]}"
    unset -n debs
done
sha256sum -c SHA256SUMS

# Test coexistence against the Sid distribution package in CI only.
apt-get install -y --no-install-recommends gamescope
sha256sum /usr/games/gamescope > distro-gamescope.sha256
# Deliberately install one at a time, without pulling in the other local packages.
apt-get install -y --no-install-recommends "./${main[0]}"
file /opt/gamescope-upstream/bin/gamescope | grep -E 'ARM aarch64|aarch64'
/usr/bin/gamescope-upstream --version 2>&1 | tee version.txt
/usr/bin/gamescope-upstream --help > help.txt 2>&1
for flag in --backend --force-orientation --force-composition-rotation --default-touch-mode --disable-layers; do
    grep -F -- "$flag" help.txt
done
grep -F 'drm => use DRM backend' help.txt
grep -F 'left, right, normal, upsidedown' help.txt
if ldd /opt/gamescope-upstream/bin/gamescope | grep -F 'not found'; then exit 1; fi

apt-get install -y --no-install-recommends "./${tools[0]}"
for name in gamescopectl gamescopestream gamescope-type; do
    test -x "/opt/gamescope-upstream/bin/$name"
done
apt-get install -y --no-install-recommends "./${wsi[0]}"
python3 - <<'PY'
import json
from pathlib import Path
manifest = Path('/opt/gamescope-upstream/share/vulkan/implicit_layer.d/VkLayer_FROG_gamescope_wsi.aarch64.json')
lib = Path(json.loads(manifest.read_text())['layer']['library_path'])
assert lib.is_file(), lib
print(lib)
PY
layer=/opt/gamescope-upstream/lib/libVkLayer_FROG_gamescope_wsi_aarch64.so
file "$layer" | grep -E 'ARM aarch64|aarch64'
if ldd "$layer" | grep -F 'not found'; then exit 1; fi
sha256sum -c distro-gamescope.sha256
dpkg-query -W gamescope gamescope-upstream gamescope-upstream-wsi gamescope-upstream-tools | tee installed-packages.txt
