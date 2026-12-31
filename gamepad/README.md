# Gamescope touch gamepad

Optional native Wayland layer-shell overlay for Gamescope 3.17.3 or newer builds with layer-shell touch hit-testing. It uses Linux uinput via libevdev to create a separate game controller. No Gamescope source patch or privileged compositor is required. X11 and Wayland games should receive the controller via their normal evdev/SDL/Steam Input paths; actual recognition must be tested on the phone.

## Controls

ABXY, two analog sticks, D-pad (analog hat), digital LB/RB and LT/RT, L3/R3, Home, Select and Start. The toggle at the top hides the controls and releases active buttons. Only visible control regions receive touch; the middle of the screen remains available to the game. The overlay requests no keyboard focus.

Start Gamescope with `--default-touch-mode 4`. The wrapper uses `GAMESCOPE_WAYLAND_DISPLAY` for the overlay without changing which display protocol Steam uses. Add the wrapper before your Steam command:

```sh
/usr/games/gamescope --backend drm --force-orientation right \
  --force-composition-rotation --disable-layers --default-touch-mode 4 \
  -e -w 1280 -h 720 -- \
  gamescope-gamepad-run "$HOME/.local/share/Steam/steamrtarm64/steam" -gamepadui
```

The wrapper starts with only the GAMEPAD toggle visible. Tap it to show the controls. Hold the red HOLD EXIT button for three seconds to exit the session; releasing or sliding off the button early cancels. The wrapper terminates its own game command and exits so that Gamescope's built-in reaper can clean up its descendants. Ordinary overlay failures do not end the session. It logs to `~/.local/state/gamescope/gamepad.log` and terminates the overlay when its game command exits. To test just the UI first without requiring access to uinput, set `GAMESCOPE_GAMEPAD_PREVIEW=1` in the launcher environment. Preview shows touch feedback but cannot send controller events.

## Device permissions

The package does not change udev permissions, load a kernel module, change your display manager or make `/dev/uinput` world-writable. Check `ls -l /dev/uinput` and `test -w /dev/uinput` as the normal session user. If the device is missing, confirm `CONFIG_INPUT_UINPUT` or load the in-tree `uinput` module manually if it was configured as a module. A scoped, temporary ACL may be used for testing if you understand that uinput can create arbitrary virtual input devices; remove it after testing. Do not run Gamescope as root. An explicit opt-in distribution-appropriate permission mechanism should be chosen after successful testing.

## Build

The `Build touch gamepad (ARM64)` workflow builds Debian Sid packages separately from Gamescope itself. `make check` runs model tests for simultaneous presses, shared button ownership, analog clamping, triggers, D-pad, hide/cancel, resize and the exit hold. It also exercises launcher exit, ordinary game exit and overlay failure isolation using mock processes. Runtime Wayland integration and session shutdown still need hardware validation.

Protocol XML is the MIT-style licensed wlroots layer-shell protocol as vendored in Valve Gamescope commit 7b1e43e0d713; xdg-shell bindings are generated from the system wayland-protocols package.
