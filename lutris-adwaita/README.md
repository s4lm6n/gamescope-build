# Lutris Libadwaita

GTK 4 Lutris UI port for Mobian/Phosh and desktop Linux. Only this branch
builds Lutris; the existing Gamescope and gamepad workflows are unchanged.

The workflow checks out the commit in `upstream-ref`, applies the patch
series and uses upstream's Debian packaging on a native Debian Sid ARM64
runner. Update the pinned ref and rebase the patches together for future
upstream releases.

## Initial port

- Native Adw.Application, Adw.ApplicationWindow and toolbar/header bar.
- Adaptive overlay sidebar, with a dedicated toggle and desktop preference.
- Separate search row and native system light/dark theme.
- Game action groups wrap on narrow screens.
- Adaptive Preferences and game/runner configuration windows with native Adwaita header bars and preference groups.
- Other installer and confirmation dialogs still use upstream GTK4 layouts.

The game database, runner, Wine/Proton/UMU, installer and runtime code are
not patched. The CI changed-file allowlist enforces that scope.

## Build

Open Actions → Lutris Libadwaita (Debian Sid ARM64), select the
`lutris-adwaita` branch, and run the workflow. Updates to the patch or
workflow on this branch also trigger a build. The artifact contains the
`lutris` Debian package. Lutris is Python and data, so Debian correctly
labels the package Architecture: all even though CI builds on ARM64.

Install the downloaded package on Debian Sid/Mobian with:

    sudo apt install ./lutris_*.deb

This package replaces the installed Lutris package rather than installing
beside it; existing game configuration and library are retained. The CI
smoke tests load the real UI template and verify the installed application's
startup, shutdown, package CLI and phone-sized configuration windows, not
actual game launches or performance on Poco F1 hardware.
