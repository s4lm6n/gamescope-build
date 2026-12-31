# Gamescope ARM64 (coinstallable)

The `coinstallable` branch uses the same upstream source and Debian Sid native ARM64 build as `main`, with a private `/opt/gamescope-upstream` prefix. It does not replace the distribution's Gamescope. Select this branch in Actions when running the workflow.

Packages from the same run:

- `gamescope-upstream`: compositor and launcher `/usr/bin/gamescope-upstream`.
- `gamescope-upstream-wsi`: optional matching Vulkan WSI layer, in a private directory. The launcher adds its directory using `VK_ADD_IMPLICIT_LAYER_PATH` (an existing `VK_IMPLICIT_LAYER_PATH` overrides this). Without the matching layer, the launcher disables Gamescope WSI to avoid mixing versions.
- `gamescope-upstream-tools`: optional client tools under `/opt/gamescope-upstream/bin`.

```sh
sudo apt install ./gamescope-upstream_*_arm64.deb
gamescope-upstream --version
gamescope-upstream --help
# Optional matching packages:
sudo apt install ./gamescope-upstream-wsi_*_arm64.deb ./gamescope-upstream-tools_*_arm64.deb
```

Check APT's proposed dependency changes first. These are Sid packages. The original `/usr/games/gamescope` and global WSI manifest are not owned by this build. No host configuration or setcap is installed. The first test should use the compositor alone.

See [Poco F1 testing and upstream findings](docs/poco-f1.md). CI tests packages and flags, not the physical phone's display, touch or GPU.
