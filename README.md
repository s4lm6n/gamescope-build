# Gamescope ARM64 builds

Upstream ValveSoftware/gamescope builds for Mobian/Debian Sid on ARM64, primarily targeting the Poco F1 (beryllium, Snapdragon 845 / Adreno 630).

## Build

Open **Actions → Gamescope ARM64 Debian packages → Run workflow**. Leave the ref blank to build the commit in `upstream-ref`, or enter an upstream tag, branch or commit. The workflow uses a native `ubuntu-24.04-arm` runner in a `debian:sid` container, runs upstream unit tests and checks the resulting packages and CLI flags. The Git SHA, submodule revisions, package versions and checksums are included in the artifacts.

No Gamescope source patches are applied. The upstream libliftoff and vkroots fallbacks remain enabled, and the upstream Meson build chooses compatible wlroots and libdisplay-info dependencies. DRM, SDL2, PipeWire and libeis are enabled. OpenVR and zenity integration are disabled; the Vulkan WSI layer is built separately.

## Packages

Download the individual artifacts from a successful run and extract the ZIP files:

| Package | Contents |
| --- | --- |
| `gamescope` | Compositor, DRM and nested backends, reaper, scripts and looks |
| `gamescope-wsi` | Optional native ARM64 Vulkan WSI layer and implicit-layer manifest |
| `gamescope-tools` | Optional gamescopectl, gamescopestream and gamescope-type |

For the first DRM test, only install the compositor:

```sh
sudo apt install ./gamescope_*_arm64.deb
```

If needed later, install the WSI and/or tools packages from the same build:

```sh
sudo apt install ./gamescope-wsi_*_arm64.deb
sudo apt install ./gamescope-tools_*_arm64.deb
```

The packages use the normal Debian `/usr/games` binary location and replace the distribution's Gamescope package. If you revert to Debian's combined package, remove the optional split packages first. The WSI layer is native AArch64, not a 32-bit or x86 compatibility layer. These are Sid packages; using them on stable Debian may require incompatible library upgrades. Check APT's proposed changes before approving. No service, seat, GPU driver, udev permissions or boot configuration is changed by the builder.

## Poco F1

See [upstream source inspection and device testing notes](docs/poco-f1.md) for the DRM rotation flags, touchscreen handling, Turnip requirements and virtual gamepad integration approach. Successful CI does not prove that the DRM output works on actual SDM845 hardware.
