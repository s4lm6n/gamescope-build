#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/bin" "$tmp/state"
export XDG_STATE_HOME="$tmp/state" GAMESCOPE_WAYLAND_DISPLAY=gamescope-test
export PATH="$tmp/bin:$PATH" TEST_DIR="$tmp"

cat >"$tmp/bin/gamescope-gamepad" <<'EOF'
#!/bin/sh
set -eu
test "$WAYLAND_DISPLAY" = gamescope-test
case " $* " in *' --exit-session '*) ;; *) exit 99;; esac
case "$TEST_MODE" in
    exit)
        while [ ! -f "$TEST_DIR/game-ready" ]; do sleep .05; done
        exit 42;;
    fail) exit 1;;
    normal)
        trap 'touch "$TEST_DIR/overlay-stopped"; exit 0' TERM
        touch "$TEST_DIR/overlay-ready"
        while :; do sleep .05; done;;
esac
EOF
cat >"$tmp/bin/mock-game" <<'EOF'
#!/bin/sh
set -eu
case "$TEST_MODE" in
    exit)
        trap 'touch "$TEST_DIR/game-stopped"; exit 0' TERM
        touch "$TEST_DIR/game-ready"
        while :; do sleep .05; done;;
    fail) sleep .1; touch "$TEST_DIR/game-finished"; exit 17;;
    normal)
        while [ ! -f "$TEST_DIR/overlay-ready" ]; do sleep .05; done
        exit 19;;
esac
EOF
chmod +x "$tmp/bin/"*

export TEST_MODE=exit
timeout 5 sh scripts/gamescope-gamepad-run mock-game
for i in 1 2 3 4 5 6 7 8 9 10; do
    [ ! -f "$tmp/game-stopped" ] || break
    sleep .05
done
test -f "$tmp/game-stopped"

export TEST_MODE=fail
status=0
timeout 5 sh scripts/gamescope-gamepad-run mock-game || status=$?
test "$status" = 17
test -f "$tmp/game-finished"

export TEST_MODE=normal
status=0
timeout 5 sh scripts/gamescope-gamepad-run mock-game || status=$?
test "$status" = 19
test -f "$tmp/overlay-stopped"
echo 'launcher: explicit exit, overlay failure isolation and normal game exit: OK'
