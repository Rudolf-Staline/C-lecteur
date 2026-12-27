CC ?= cc
PKGS = gtk+-3.0 gstreamer-1.0
CFLAGS ?= -O2 -Wall -Wextra -Wno-unused-parameter -std=c11 $(shell pkg-config --cflags $(PKGS))
LDLIBS ?= $(shell pkg-config --libs $(PKGS)) -lm
CORE = src/catalog.c src/audio.c
HEADERS = src/catalog.h src/audio.h
PREFIX ?= /usr
BIN = $(DESTDIR)$(PREFIX)/bin
DATA = $(DESTDIR)$(PREFIX)/share

.PHONY: all clean test install deb
all: onde-studio
onde-studio: src/main.c $(CORE) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/main.c $(CORE) $(LDFLAGS) -o $@ $(LDLIBS)
build/test: tests/test.c $(CORE) $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test.c $(CORE) $(LDFLAGS) -o $@ $(LDLIBS)
test: build/test
	./build/test
install: onde-studio
	install -Dm755 onde-studio $(BIN)/onde-studio
	install -Dm644 packaging/onde-studio.desktop $(DATA)/applications/onde-studio.desktop
	install -d $(DATA)/onde-studio
	install -m644 assets/* $(DATA)/onde-studio/
deb: onde-studio
	test "$$(dpkg --print-architecture)" = amd64
	rm -rf build/pkg
	$(MAKE) install DESTDIR=$(CURDIR)/build/pkg PREFIX=/usr
	install -Dm644 packaging/control build/pkg/DEBIAN/control
	dpkg-deb --root-owner-group -Zxz --build build/pkg onde-studio_1.0.0_amd64.deb
clean:
	rm -rf build onde-studio onde-studio_1.0.0_amd64.deb
