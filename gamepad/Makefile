CC ?= cc
PREFIX ?= /usr
BINDIR ?= $(PREFIX)/bin
PKGS = wayland-client cairo libevdev
# xdg_popup is referenced by the official layer-shell protocol.
XDG_XML = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
LAYER_XML = protocol/wlr-layer-shell-unstable-v1.xml
SCANNER ?= wayland-scanner
CFLAGS ?= -O2 -g
WARN = -std=c11 -Wall -Wextra -Wpedantic
.PHONY: all check test install clean
all: build/gamescope-gamepad
build:
	mkdir -p $@
build/wlr-layer-shell-client-protocol.h: $(LAYER_XML) | build
	$(SCANNER) client-header $< $@
build/wlr-layer-shell-protocol.c: $(LAYER_XML) | build
	$(SCANNER) private-code $< $@
build/xdg-shell-protocol.c: $(XDG_XML) | build
	$(SCANNER) private-code $< $@
build/gamescope-gamepad: src/main.c src/model.c src/model.h build/wlr-layer-shell-client-protocol.h build/wlr-layer-shell-protocol.c build/xdg-shell-protocol.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc -Ibuild $(shell pkg-config --cflags $(PKGS)) src/main.c src/model.c build/wlr-layer-shell-protocol.c build/xdg-shell-protocol.c $(LDFLAGS) $(shell pkg-config --libs $(PKGS)) -lm -o $@
build/model-test: tests/model-test.c src/model.c src/model.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/model.c tests/model-test.c $(LDFLAGS) -lm -o $@
check test: build/model-test
	./build/model-test
	sh tests/launcher-test.sh
install: all
	install -D -m755 build/gamescope-gamepad $(DESTDIR)$(BINDIR)/gamescope-gamepad
	install -D -m755 scripts/gamescope-gamepad-run $(DESTDIR)$(BINDIR)/gamescope-gamepad-run
clean:
	rm -rf build
