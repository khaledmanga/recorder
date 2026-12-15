PKG_NAME = tsnap
VERSION  = 1.0.0
ARCH     = $(shell dpkg --print-architecture)
DEB_DIR  = build/$(PKG_NAME)_$(VERSION)_$(ARCH)

CFLAGS   = -O2 -Wall -Wextra $(shell pkg-config --cflags pangocairo)
LDFLAGS  = $(shell pkg-config --libs pangocairo) -lutil

all: $(PKG_NAME)

$(PKG_NAME): tsnap.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)
	strip $@

deb: $(PKG_NAME)
	rm -rf build
	mkdir -p $(DEB_DIR)/DEBIAN
	mkdir -p $(DEB_DIR)/usr/bin
	mkdir -p $(DEB_DIR)/etc/profile.d
	cp $(PKG_NAME) $(DEB_DIR)/usr/bin/
	printf 'eval "$$(tsnap --init)"\n' > $(DEB_DIR)/etc/profile.d/tsnap.sh
	chmod 755 $(DEB_DIR)/usr/bin/$(PKG_NAME) $(DEB_DIR)/etc/profile.d/tsnap.sh
	printf "Package: $(PKG_NAME)\nVersion: $(VERSION)\nSection: utils\nPriority: optional\nArchitecture: $(ARCH)\nDepends: libcairo2, libpango-1.0-0, libpangocairo-1.0-0, fonts-jetbrains-mono\nMaintainer: Local User <user@localhost>\nDescription: Terminal command and ANSI output screenshot tool\n" > $(DEB_DIR)/DEBIAN/control
	dpkg-deb --build $(DEB_DIR) $(PKG_NAME)_$(VERSION)_$(ARCH).deb

clean:
	rm -rf $(PKG_NAME) build *.deb
