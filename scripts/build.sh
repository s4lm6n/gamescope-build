#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
source_dir=$(realpath "${1:?upstream source directory required}")
mkdir -p "${2:?artifact directory required}"
output=$(realpath "$2")
[[ $(dpkg --print-architecture) == arm64 ]]
[[ $(uname -m) == aarch64 ]]
[[ ! -e "$source_dir/debian" ]] || { echo 'Expected a fresh upstream checkout' >&2; exit 1; }

cd "$source_dir"
sha=$(git rev-parse HEAD)
short=$(git rev-parse --short=12 HEAD)
commit_date=$(git show -s --format=%cd --date=format:%Y%m%d HEAD)
tag=$(git describe --tags --abbrev=0 --match '[0-9]*' --match 'v[0-9]*' 2>/dev/null || echo 0)
tag=${tag#v}
[[ "$tag" =~ ^[0-9]+([.][0-9]+)*$ ]] || { echo "Unexpected upstream tag: $tag" >&2; exit 1; }
version="${tag}+git${commit_date}.${short}-1~mobian1"
dpkg --validate-version "$version"

cp -a "$root/debian" ./debian
cp LICENSE debian/copyright
chmod +x debian/rules
cat > debian/changelog <<CHANGELOG
gamescope ($version) unstable; urgency=medium

  * Build upstream commit $sha for ARM64 Mobian.

 -- Gamescope Build <builder@localhost>  $(git show -s --format=%cD HEAD)
CHANGELOG

dpkg-checkbuilddeps
# debhelper configures Meson with --wrap-mode=nodownload; prefetch the pinned wraps.
meson subprojects download glm stb
# dh_auto_configure disables Meson network downloads. Fetch the upstream
# pinned wrap sources (not Git submodules) before starting Debian packaging.
meson subprojects download glm stb
# The CI build runs upstream's tests through dh_auto_test; no GPU is needed.
dpkg-buildpackage -b -us -uc 2>&1 | tee "$root/build.log"

for package in gamescope gamescope-wsi gamescope-tools; do
    deb="../${package}_${version}_arm64.deb"
    [[ -f "$deb" ]]
    cp "$deb" "$output/"
done
cp "../gamescope_${version}_arm64.buildinfo" "../gamescope_${version}_arm64.changes" "$output/"
{
    printf 'Upstream: https://github.com/ValveSoftware/gamescope/commit/%s\n' "$sha"
    printf 'Version: %s\n' "$version"
    git submodule status --recursive
    gcc --version | head -1
    meson --version
    dpkg --print-architecture
    cat /etc/os-release
    printf '\nBuild package versions:\n'
    dpkg-query -W
} > "$output/build-info.txt"
meson configure build-deb > "$output/meson-options.txt"
(cd "$output" && sha256sum ./*.deb > SHA256SUMS)
