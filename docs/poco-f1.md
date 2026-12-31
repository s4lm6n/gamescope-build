# Poco F1: upstream compatibility notes

Inspected upstream commit [`7b1e43e0d713`](https://github.com/ValveSoftware/gamescope/commit/7b1e43e0d713808195b561b1544a9c37ad6ad2a0), dated 2026-12-22. No runtime tests were performed on Mobian or the phone.

## ARM64 and display rotation

Debian Sid already builds Gamescope for ARM64. Upstream uses Meson, C++23 for the compositor, Vulkan compute and wlroots 0.20. Native AArch64 is therefore a reasonable build target; no x86 emulation or cross-build is needed for Gamescope itself. The upstream WSI build requires Vulkan-Headers 1.4.335 or newer (present-timing revision 3); this is a build-time requirement, not a claim that the Adreno GPU supports every Vulkan 1.4 feature.

The upstream [CLI parser](https://github.com/ValveSoftware/gamescope/blob/7b1e43e0d713808195b561b1544a9c37ad6ad2a0/src/main.cpp#L186-L208) and [DRM implementation](https://github.com/ValveSoftware/gamescope/blob/7b1e43e0d713808195b561b1544a9c37ad6ad2a0/src/Backends/DRMBackend.cpp#L4830-L4908) support:

| Option | Effect |
| --- | --- |
| `--backend drm` | Standalone DRM/KMS (not a nested Phosh window) |
| `--force-orientation left` | Internal connector 90°; logical width/height exchanged |
| `--force-orientation right` | Internal connector 270° |
| `--force-orientation normal` | 0° |
| `--force-orientation upsidedown` | 180° |
| `--force-composition-rotation` | Rotate via Vulkan composition even if a plane advertises scanout rotation |
| `--disable-layers` | Disable libliftoff hardware-plane usage for troubleshooting |
| `--default-touch-mode 4` | Touch passthrough, not a rotation or gamepad switch |
| `--expose-wayland` | Allow native Wayland XDG clients |

The upstream [composited rotation commit](https://github.com/ValveSoftware/gamescope/commit/38fb50fcae8bbfd7c174aff4a911327cec069ffc) specifically addresses devices unable to rotate at scanout. In [issue #2426](https://github.com/ValveSoftware/gamescope/issues/2426), an SDM845/Adreno 630 user reported repeated invalid-argument flips on 3.16.24, then confirmed 3.16.29 worked. This is strong evidence for using newer upstream rather than maintaining a custom rotation shader, but it does not replace testing on beryllium.

Upstream already checks plane rotation bitmasks and uses composition if the selected primary plane cannot rotate. Prefer automatic fallback first; try explicit composition and disabled layers if hardware scanout fails. `-w/-h` set the game resolution, not a DRM panel mode. The Poco F1 panel is physically 1080x2246; the logical landscape output should be 2246x1080 when rotated. Let KMS choose its native mode rather than requesting a custom mode.

Example (only from an active, correctly authorized graphical VT/seat with existing compositor released):

```sh
/usr/games/gamescope --backend drm \
  --force-orientation left --force-composition-rotation \
  --disable-layers --default-touch-mode 4 --expose-wayland \
  -w 1280 -h 720 -- your-game
```

Try `right` if the orientation is reversed. Use a separate test VT, a remote session and a timed return to the original VT as in the previous Mobian tests; do not run this over the active Phosh DRM session or make it the default session until tested. Avoid real-time scheduling/CAP_SYS_NICE during initial Turnip testing. Remove `--disable-layers` and `--force-composition-rotation` one at a time only after a working baseline. A nested `--backend wayland` run inside Phosh is a safer initial graphics check.

## Touchscreen

[`wlserver.cpp`](https://github.com/ValveSoftware/gamescope/blob/7b1e43e0d713808195b561b1544a9c37ad6ad2a0/src/wlserver.cpp#L513-L547) associates I2C/SPI touchscreen devices with the internal connector. The FT8719 is I2C; the heuristic should suit it if the udev parent and internal connector are identified. [Both touch down and motion](https://github.com/ValveSoftware/gamescope/blob/7b1e43e0d713808195b561b1544a9c37ad6ad2a0/src/wlserver.cpp#L4164-L4284) apply that connector's orientation to normalized coordinates before scaling:

- Left: `(1-y, x)`
- Right: `(y, 1-x)`
- Normal: `(x, y)`
- Upsidedown: `(1-x, 1-y)`

No independent touch rotation flag is present. Do not apply an additional libinput calibration rotation if Gamescope is already rotating touch correctly. Check each corner, dragging and simultaneous touch with mode 4; compare mode 1 (left-mouse emulation) for games not handling touch. If touch does not rotate, first look for the log `associating connector ... with touch input device ...` and verify the kernel/libinput axes, before proposing a patch. EBBG/Tianma panel variants should use the same general approach but need physical validation.

## Adreno 630 / Turnip

Mesa's [Freedreno/Turnip documentation](https://docs.mesa3d.org/drivers/freedreno.html) covers Adreno A6xx. Upstream Gamescope has an explicit Qualcomm shader-layout optimization in `rendervulkan.cpp` (vendor 0x5143), but that is not full certification for the Poco F1. DRM backend checks for `VK_EXT_physical_device_drm`, matching primary/render nodes and compatible KMS planes/imports. Its Vulkan device creation also requires external memory/semaphore file descriptors, DMA-BUF and robustness2, and requests dynamic rendering, timeline semaphores, scalar block layout, sampler YCbCr conversion, null descriptors and formatless storage image writes. For DRM modifier paths it checks `VK_EXT_image_drm_format_modifier` and `VK_EXT_queue_family_foreign`; missing foreign-queue support disables modifiers. Nested WSI additionally requires swapchain/present ID and present wait extensions. See [`rendervulkan.cpp`](https://github.com/ValveSoftware/gamescope/blob/7b1e43e0d713808195b561b1544a9c37ad6ad2a0/src/rendervulkan.cpp#L437-L707).

Read-only device diagnostics (run manually, no host modifications):

```sh
uname -m
ls -l /dev/dri
vulkaninfo --summary
vulkaninfo | grep -E 'VK_EXT_(physical_device_drm|image_drm_format_modifier|queue_family_foreign|external_memory_dma_buf|robustness2)|VK_KHR_(external_memory_fd|external_semaphore_fd|present_id|present_wait)'
ls /usr/share/vulkan/icd.d
loginctl seat-status seat0
```

Confirm that the selected Vulkan device is Turnip/Adreno 630 rather than llvmpipe/lavapipe. `--prefer-vk-device` accepts `vendor:device` hex IDs; use actual `vulkaninfo` results rather than guessing. If there is an atomic-commit failure, collect the full Gamescope DRM/Vulkan log and kernel DRM messages; do not suppress extension checks or assume a rotation patch will fix modifier/import errors. CI cannot verify real scanout, DMA-BUF compatibility, touch or GPU performance. An older [Adreno 630 report (#892)](https://github.com/ValveSoftware/gamescope/issues/892) failed on Mesa 23.1.1, while another user reported working on a Xiaomi Mix 2S with Adreno 630. Driver and kernel differences matter.

## Virtual gamepad

Gamescope does not contain a touchscreen gamepad UI or a virtual joystick backend. Its `gamescope-action-binding` protocol is keyboard-only and `InputEmulation.cpp` handles keyboard/pointer through libeis, not joystick axes. Touch passthrough forwards touch to clients; it cannot magically convert that touch into Xbox-style controller input.

A companion program can create an evdev virtual gamepad with [Linux uinput](https://docs.kernel.org/input/uinput.html) and expose standard `BTN_GAMEPAD` buttons and `ABS_X/Y/RX/RY` axes. Games/SDL/Steam Input read that separate input device. A visible touchscreen controller also needs a touch-consuming overlay inside the Gamescope session (test surface focus, multitouch, visibility above both Xwayland and native games, cancellation/release when hidden). A Phosh-only overlay cannot appear over standalone DRM Gamescope. Use `--expose-wayland` to test a suitable client in the session. Do not double-route the overlay's touch into the game. Confirm `/dev/uinput` availability and scoped permissions; do not grant world-writable input devices or run Gamescope as root to make them accessible. A real gamepad overlay is a separate project, not included in these packages, and no controller input privileges are installed automatically.
