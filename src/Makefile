# 	Copyright 2018 Carnegie Mellon University. All Rights Reserved.
#
# 	NO WARRANTY. THIS CARNEGIE MELLON UNIVERSITY AND SOFTWARE ENGINEERING
# 	INSTITUTE MATERIAL IS FURNISHED ON AN "AS-IS" BASIS. CARNEGIE MELLON
# 	UNIVERSITY MAKES NO WARRANTIES OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
# 	AS TO ANY MATTER INCLUDING, BUT NOT LIMITED TO, WARRANTY OF FITNESS FOR
# 	PURPOSE OR MERCHANTABILITY, EXCLUSIVITY, OR RESULTS OBTAINED FROM USE OF
# 	THE MATERIAL. CARNEGIE MELLON UNIVERSITY DOES NOT MAKE ANY WARRANTY OF
# 	ANY KIND WITH RESPECT TO FREEDOM FROM PATENT, TRADEMARK, OR COPYRIGHT
# 	INFRINGEMENT.
#
# 	Released under a GNU GPL 2.0-style license, please see license.txt or
# 	contact permission@sei.cmu.edu for full terms.
#
# 	[DISTRIBUTION STATEMENT A] This material has been approved for public
# 	release and unlimited distribution.  Please see Copyright notice for
# 	non-US Government use and distribution. Carnegie Mellon® and CERT® are
# 	registered in the U.S. Patent and Trademark Office by Carnegie Mellon
# 	University.
#
# 	This Software includes and/or makes use of the following Third-Party
# 	Software subject to its own license:
# 	1. wmediumd (https://github.com/bcopeland/wmediumd)
# 		Copyright 2011 cozybit Inc..
# 	2. mac80211_hwsim (https://github.com/torvalds/linux/blob/master/drivers/net/wireless/mac80211_hwsim.c)
# 		Copyright 2008 Jouni Malinen <j@w1.fi>
# 		Copyright (c) 2011, Javier Lopez <jlopex@gmail.com>
#
# 	DM17-0952

VERSION_STR="\"2.5.0\""
VERSION=2.5.0

RELEASEDATE=$(shell date -u +%FT%T.000000%:z)
TIMESTAMP=$(shell date -u +%FT%T.000000)
DATE=$(shell date +%s)

# check whether we are cross compiling for openwrt
ifdef CROSS
OUTDIR := .
MAN := man/
else
OUTDIR := ../bin
MAN := ../man
endif

# define the compile and linker for each target
wmasterd-x86_64-w64-mingw32: CC=x86_64-w64-mingw32-gcc
wmasterd-x86_64-w64-mingw32: LD=x86_64-w64-mingw32-ld
gelled-x86_64-w64-mingw32: CC=x86_64-w64-mingw32-gcc
gelled-x86_64-w64-mingw32: LD=x86_64-w64-mingw32-ld
gelled-ctrl-x86_64-w64-mingw32: CC=x86_64-w64-mingw32-gcc
gelled-ctrl-x86_64-w64-mingw32: LD=x86_64-w64-mingw32-ld
#gelled-gui-x86_64-w64-mingw32: CC=x86_64-w64-mingw32-gcc
#gelled-gui-x86_64-w64-mingw32: LD=x86_64-w64-mingw32-ld
rpm-x86_64-Linux: ARCH=x86_64
welled-debian-x86_64-Linux: ARCH=amd64
wmasterd-debian-x86_64-Linux: ARCH=amd64

# on kali, install:
# libnl-genl-3-dev libnl-3-dev libnl-genl-3 libnl-route-3-dev

# TODO: remove this libnl stuff
# Look for libnl libraries
PKG_CONFIG ?= pkg-config
NL3FOUND := $(shell $(PKG_CONFIG) --atleast-version=3 libnl-3.0 && echo Y)
NL31FOUND := $(shell $(PKG_CONFIG) --exact-version=3.1 libnl-3.1 && echo Y)
NL3xFOUND := $(shell $(PKG_CONFIG) --atleast-version=3.2 libnl-3.0 && echo Y)

CFLAGS = -g -Wall -O2 -Wformat -Wformat-security
LDFLAGS =

ifeq ($(NL3xFOUND),Y)
# libnl 3.2 might be found as 3.2 and 3.0
NL3FOUND = N
CFLAGS += -DCONFIG_LIBNL30
LDFLAGS += -lnl-genl-3
NLLIBNAME = libnl-3.0
endif

ifeq ($(NL3FOUND),Y)
CFLAGS += -DCONFIG_LIBNL30
LDFLAGS += -lnl-genl
NLLIBNAME = libnl-3.0
endif

# nl-3.1 has a broken libnl-gnl-3.1.pc file
# as show by pkg-config --debug --libs --cflags --exact-version=3.1 libnl-genl-3.1;echo $?
ifeq ($(NL31FOUND),Y)
CFLAGS += -DCONFIG_LIBNL30
LDFLAGS += -lnl-genl
NLLIBNAME = libnl-3.1
endif

ifeq ($(NLLIBNAME),)
$(warning Cannot find development files for any supported version of libnl)
endif

LDFLAGS += $(shell $(PKG_CONFIG) --libs $(NLLIBNAME))
CFLAGS += $(shell $(PKG_CONFIG) --cflags $(NLLIBNAME))
NLVERSION :=$(shell $(PKG_CONFIG) --print-provides $(NLLIBNAME))

CFLAGS+=-DVERSION_STR=$(VERSION_STR)

DISTRO := $(shell if [ -f "/etc/redhat-release" ]; then echo rhel; elif [ -f "/etc/debian_version" ]; then echo debian; fi)

LDFLAGS += -lpthread

.PHONY: all wireless gps openwrt dist clean doc esx source install-wireless install-gps uninstall-wireless uninstall-gps install-driver uninstall-driver rpm debian

# does not include openwrt
all: esx linux windows vyos offline-bundle

linux: x86_64-Linux

x86_64-Linux: welled gelled gelled-ctrl wmasterd

# vyos 1.1.7 differs due to older libc version
x86_64-Linux-vyos: welled-x86_64-Linux-vyos gelled-ctrl-x86_64-Linux-vyos

windows:  x86_64-w64-mingw32

x86_64-w64-mingw32: gelled-x86_64-w64-mingw32 gelled-ctrl-x86_64-w64-mingw32 wmasterd-x86_64-w64-mingw32 #gelled-gui-x86_64-w64-mingw32

# called from the openwrt build system
openwrt: welled-$(CROSS:-=) gelled-ctrl-$(CROSS:-=)
	mkdir -p ../../../package/welled/dist/$(CROSS:-=)/
	cp $(OUTDIR)/welled ../../../package/welled/dist/$(CROSS:-=)/
	cp $(OUTDIR)/gelled-ctrl ../../../package/welled/dist/$(CROSS:-=)/
	if [ -f ../../../bin/x86/packages/base/welled_$(VERSION)_$(ARCH).ipk ]; then cp ../../../bin/x86/packages/base/welled_$(VERSION)_$(ARCH).ipk ../../../package/welled/dist/$(CROSS:-=)/; cp ../../../bin/x86/packages/base/welled_$(VERSION)_$(ARCH).ipk ../../../package/welled/dist/$(CROSS:-=)/welled_$(VERSION)_$(CROSS:-=).ipk; fi
	if [ -f ../../../bin/x86/packages/base/kmod-mac80211-hwsim*ipk ]; then cp ../../../bin/x86/packages/base/kmod-mac80211-hwsim*ipk ../../../package/welled/dist/$(CROSS:-=)/; fi
	if [ -f ../../../bin/x86/packages/kernel/kmod-mac80211-hwsim*ipk ]; then cp ../../../bin/x86/packages/kernel/kmod-mac80211-hwsim*ipk ../../../package/welled/dist/$(CROSS:-=)/; fi

# default is 64 bit
welled:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm
	mkdir -p ../dist/x86_64-Linux/
	cp $(OUTDIR)/welled ../dist/x86_64-Linux/

welled-x86_64-Linux-vyos:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS) -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
	mkdir -p ../dist/x86_64-Linux-vyos/
	cp $(OUTDIR)/welled ../dist/x86_64-Linux-vyos/

welled-i486-openwrt-linux-uclibc:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS) -DAF_VSOCK=40 -D_OPENWRT
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm

welled-i486-openwrt-linux-musl:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS) -DAF_VSOCK=40 -D_OPENWRT
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm

welled-x86_64-openwrt-linux-uclibc:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS) -DAF_VSOCK=40 -D_OPENWRT
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm

welled-x86_64-openwrt-linux-musl:
	mkdir -p $(OUTDIR)
	$(CC) welled.c -c $(LDFLAGS) $(CFLAGS) -DAF_VSOCK=40 -D_OPENWRT
	$(CC) nodes.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) framing.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) hexdump.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) wmclient.c -c $(LDFLAGS) $(CFLAGS)
	$(CC) -o $(OUTDIR)/welled welled.o nodes.o framing.o wmclient.o hexdump.o $(LDFLAGS) -lnl-route-3 -lm

# default is 64 bit
gelled-gui:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/$@ $@.c $(CFLAGS) -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs osmgpsmap-1.0 gtk+-3.0` -lpthread -lm -lgps
	mkdir -p ../dist/x86_64-Linux
	cp $(OUTDIR)/gelled-gui ../dist/x86_64-Linux/

#gelled-gui-x86_64-w64-mingw32:
#	mkdir -p $(OUTDIR)
#	$(CC) -o $(OUTDIR)/$@ gelled-gui.c $(CFLAGS) -DVERSION_STR=$(VERSION_STR) -L/usr/x86_64-w64-mingw32/sys-root/mingw/lib -g -D_POSIX -static -lgtk+-3.0 -lpthread -lm -lgps
#	mkdir -p ../dist/x86_64-Linux
#	cp $(OUTDIR)/$@.exe ../dist/x86_64-Linux/

# default is 64 bit
gelled-ctrl:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0`
	mkdir -p ../dist/x86_64-Linux
	cp $(OUTDIR)/gelled-ctrl ../dist/x86_64-Linux/

gelled-ctrl-x86_64-Linux-vyos:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0` -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
	mkdir -p ../dist/x86_64-Linux
	cp $(OUTDIR)/gelled-ctrl ../dist/x86_64-Linux/

gelled-ctrl-i486-openwrt-linux-uclibc:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0`

gelled-ctrl-i486-openwrt-linux-musl:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0`

gelled-ctrl-x86_64-openwrt-linux-uclibc:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0`

gelled-ctrl-x86_64-openwrt-linux-musl:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled-ctrl gelled-ctrl.c framing.c hexdump.c -DVERSION_STR=$(VERSION_STR) `pkg-config --cflags --libs glib-2.0`

gelled-ctrl-x86_64-w64-mingw32:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/$@ gelled-ctrl.c framing.c hexdump.c -I/usr/x86_64-w64-mingw32/sys-root/mingw/include/glib-2.0/include -I/usr/x86_64-w64-mingw32/sys-root/mingw/include/glib-2.0 -I/usr/x86_64-w64-mingw32/sys-root/mingw/lib/glib-2.0/include/ -DVERSION_STR=$(VERSION_STR) -L/usr/x86_64-w64-mingw32/sys-root/mingw/lib -g -D_POSIX -static -lglib-2.0 -lole32 -lwinmm -lintl -fstack-protector -lws2_32 -luuid
	mkdir -p ../dist/x86_64-w64-mingw32/
	cp $(OUTDIR)/$@.exe ../dist/x86_64-w64-mingw32/

# default is 64 bit
gelled:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/gelled gelled.c framing.c wmclient.c -DVERSION_STR=$(VERSION_STR) -lpthread -lm -lpng -lcurl
	mkdir -p ../dist/x86_64-Linux
	cp $(OUTDIR)/gelled ../dist/x86_64-Linux/

gelled-x86_64-w64-mingw32:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/$@ gelled.c framing.c wmclient.c -DVERSION_STR=$(VERSION_STR) -g -D_POSIX -DCURL_STATICLIB -static -lm -lpng -lcurl -lz -lssl -lcrypto -lgdi32 -lssh2 -lwldap32 -lidn -liconv -lws2_32 -fstack-protector -lidn2 -lcrypt32 -lbcrypt -lmincore
	mkdir -p ../dist/x86_64-w64-mingw32/
	cp $(OUTDIR)/$@.exe ../dist/x86_64-w64-mingw32/

# default is 64 bit
wmasterd:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/wmasterd wmasterd.c framing.c hexdump.c $(CFLAGS) -lm -lpthread
	mkdir -p ../dist/x86_64-Linux
	cp $(OUTDIR)/wmasterd ../dist/x86_64-Linux/

# differs because of older libc version
wmasterd-esx:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/$@ wmasterd.c framing.c hexdump.c $(CFLAGS) -D_ESX -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -lm -lpthread
	mkdir -p ../dist/esx
	cp $(OUTDIR)/$@ ../dist/esx/wmasterd

wmasterd-x86_64-w64-mingw32:
	mkdir -p $(OUTDIR)
	$(CC) -o $(OUTDIR)/$@ wmasterd.c framing.c hexdump.c windows_error.c -DVERSION_STR=$(VERSION_STR) -g -D_POSIX -static -lpthread -lws2_32
	mkdir -p ../dist/x86_64-w64-mingw32/
	cp $(OUTDIR)/wmasterd-x86_64-w64-mingw32* ../dist/x86_64-w64-mingw32/

clean:
	rm -f *.o $(OUTDIR)/* welled-*.deb ../wmasterd.tgz
	rm -rf ../html ../latex welled-*-vyos/ welled-*/ ../rpmbuild

source: clean
	cd ../..; tar --exclude=.git --exclude=dist --exclude=drivers -cjvf welled_$(VERSION)_src.tar.bz2 welled/; cd -

zip: clean
	rm ../../welled_$(VERSION)_src.zip
	cd ../..; zip --exclude=welled/.git/* --exclude=welled/dist/* --exclude=welled/drivers/* -r welled_$(VERSION)_src.zip welled/; cd -

offline-bundle: wmasterd-esx
	../scripts/build_vib.sh $(VERSION)

doc:
	cd ..; doxygen Doxyfile; cd -

man: welled.8 wmasterd.8 gelled-ctrl.8 gelled.8

welled.8: welled
	mkdir -p $(MAN)
	help2man -N -s 8 -o $(MAN)/$@ -I $(MAN)/welled.in -n "emulate wireless networks" $(OUTDIR)/welled
	gzip -k -f $(MAN)/welled.8

wmasterd.8: wmasterd
	mkdir -p $(MAN)
	help2man -N -s 8 -o $(MAN)/$@ -I $(MAN)/wmasterd.in -n "wireless master daemon" $(OUTDIR)/wmasterd
	gzip -k -f $(MAN)/wmasterd.8

gelled-ctrl.8: gelled-ctrl
	mkdir -p $(MAN)
	help2man -N -s 8 -o $(MAN)/$@ -I $(MAN)/gelled-ctrl.in -n "control gps emulation" $(OUTDIR)/gelled-ctrl
	gzip -k -f $(MAN)/$@

gelled.8: gelled
	mkdir -p $(MAN)
	help2man -N -s 8 -o $(MAN)/$@ -I $(MAN)/gelled.in -n "emulate GPS data stream" $(OUTDIR)/gelled
	gzip -k -f $(MAN)/$@

dist: doc all

	cd ../..; tar --exclude=.git --exclude=android/packages -cjvf welled_$(VERSION)_dist.tar.bz2 welled/; cd -

welled-debian: PACKAGE=welled
welled-debian: SUMMARY=wireless emulation link layer exchange daemon
welled-debian: DEPENDS=libnl-3-200, libnl-genl-3-200, libglib2.0-0t64 | libglib2.0-0, libpng16-16t64 | libpng16-16, libcurl4t64 | libcurl4
welled-debian: welled gelled gelled-ctrl
	mkdir -p welled-$(VERSION)/DEBIAN/
	mkdir -p welled-$(VERSION)/etc/
	mkdir -p welled-$(VERSION)/bin/
	mkdir -p welled-$(VERSION)/lib/systemd/system/
	mkdir -p welled-$(VERSION)/usr/share/man/man8/
	cp ../DEBIAN/control  welled-$(VERSION)/DEBIAN/
	sed -i "s/PACKAGE/$(PACKAGE)/"  welled-$(VERSION)/DEBIAN/control
	sed -i "s/VERSION/$(VERSION)/"  welled-$(VERSION)/DEBIAN/control
	sed -i "s/Architecture: all/Architecture: $(ARCH)/"  welled-$(VERSION)/DEBIAN/control
	sed -i "s/^Depends:.*/Depends: $(DEPENDS)/"  welled-$(VERSION)/DEBIAN/control
	sed -i "s/^Description:.*/Description: $(SUMMARY)/"  welled-$(VERSION)/DEBIAN/control
	cp $(OUTDIR)/welled welled-$(VERSION)/bin/
	cp $(OUTDIR)/gelled welled-$(VERSION)/bin/
	cp $(OUTDIR)/gelled-ctrl welled-$(VERSION)/bin/
	cp ../scripts/welled.path welled-$(VERSION)/lib/systemd/system/
	cp ../scripts/welled.service welled-$(VERSION)/lib/systemd/system/
	cp ../scripts/gelled.service welled-$(VERSION)/lib/systemd/system/gelled.service
	cp ../scripts/gelled.path welled-$(VERSION)/lib/systemd/system/gelled.path
	cp ../doc/welled.conf welled-$(VERSION)/etc/
	cp ../man/welled.8.gz welled-$(VERSION)/usr/share/man/man8/
	cp ../man/gelled.8.gz welled-$(VERSION)/usr/share/man/man8/
	cp ../man/gelled-ctrl.8.gz welled-$(VERSION)/usr/share/man/man8/
	dpkg-deb --root-owner-group -b welled-$(VERSION)
	rm -rf welled-$(VERSION)

wmasterd-debian: PACKAGE=wmasterd
wmasterd-debian: SUMMARY=wireless master daemon for welled
wmasterd-debian: DEPENDS=libc6
wmasterd-debian: wmasterd
	mkdir -p wmasterd-$(VERSION)/DEBIAN/
	#mkdir -p wmasterd-$(VERSION)/etc/
	mkdir -p wmasterd-$(VERSION)/bin/
	mkdir -p wmasterd-$(VERSION)/lib/systemd/system/
	mkdir -p wmasterd-$(VERSION)/usr/share/man/man8/
	cp ../DEBIAN/control  wmasterd-$(VERSION)/DEBIAN/
	sed -i "s/PACKAGE/$(PACKAGE)/"  wmasterd-$(VERSION)/DEBIAN/control
	sed -i "s/VERSION/$(VERSION)/"  wmasterd-$(VERSION)/DEBIAN/control
	sed -i "s/Architecture: all/Architecture: $(ARCH)/"  wmasterd-$(VERSION)/DEBIAN/control
	sed -i "s/^Depends:.*/Depends: $(DEPENDS)/"  wmasterd-$(VERSION)/DEBIAN/control
	sed -i "s/^Description:.*/Description: $(SUMMARY)/"  wmasterd-$(VERSION)/DEBIAN/control
	cp $(OUTDIR)/wmasterd wmasterd-$(VERSION)/bin/
	cp ../scripts/wmasterd.path wmasterd-$(VERSION)/lib/systemd/system/
	cp ../scripts/wmasterd.service wmasterd-$(VERSION)/lib/systemd/system/
	cp ../man/wmasterd.8.gz wmasterd-$(VERSION)/usr/share/man/man8/
	dpkg-deb --root-owner-group -b wmasterd-$(VERSION)
	rm -rf wmasterd-$(VERSION)

welled-debian-x86_64-Linux: x86_64-Linux welled-debian
	mv welled-$(VERSION).deb ../dist/x86_64-Linux/
	rm -rf welled-$(VERSION) welled-$(VERSION).deb

wmasterd-debian-x86_64-Linux: x86_64-Linux wmasterd-debian
	mv wmasterd-$(VERSION).deb ../dist/x86_64-Linux/
	rm -rf wmasterd-$(VERSION) wmasterd-$(VERSION).deb

debian-vyos:
	mkdir -p welled-$(VERSION)-vyos/DEBIAN/
	mkdir -p welled-$(VERSION)-vyos/etc/
	mkdir -p welled-$(VERSION)-vyos/bin/
	mkdir -p welled-$(VERSION)-vyos/etc/init.d/
	cp ../DEBIAN/control  welled-$(VERSION)-vyos/DEBIAN/
	sed -i "s/PACKAGE/welled/"  welled-$(VERSION)-vyos/DEBIAN/control
	sed -i "s/VERSION/$(VERSION)/"  welled-$(VERSION)-vyos/DEBIAN/control
	sed -i "s/Architecture: all/Architecture: amd64/"  welled-$(VERSION)-vyos/DEBIAN/control
	cp $(OUTDIR)/welled welled-$(VERSION)-vyos/bin/
	cp $(OUTDIR)/gelled-ctrl welled-$(VERSION)-vyos/bin/
	cp ../scripts/init-welled-vyos welled-$(VERSION)-vyos/etc/init.d/welled
	chmod +x welled-$(VERSION)-vyos/etc/init.d/welled
	install -m 644 ../doc/welled.conf welled-$(VERSION)-vyos/etc/
	dpkg-deb --root-owner-group -b welled-$(VERSION)-vyos

vyos: x86_64-Linux-vyos debian-vyos
	mv welled-$(VERSION)-vyos.deb ../dist/x86_64-Linux-vyos/
	rm -rf welled-$(VERSION)-vyos


rpm: RPMTOP=$(abspath ../rpmbuild)
rpm: RPMARCH=$(or $(ARCH),$(shell uname -m))
rpm:
	rm -rf $(RPMTOP)/BUILD $(RPMTOP)/BUILDROOT $(RPMTOP)/RPMS $(RPMTOP)/SRPMS $(RPMTOP)/SOURCES $(RPMTOP)/SPECS $(RPMTOP)/tmp $(RPMTOP)/welled-$(VERSION)
	for d in RPMS SRPMS BUILD SOURCES SPECS tmp; do mkdir -p $(RPMTOP)/$$d; done
	mkdir -p $(RPMTOP)/welled-$(VERSION)/etc/
	mkdir -p $(RPMTOP)/welled-$(VERSION)/bin/
	mkdir -p $(RPMTOP)/welled-$(VERSION)/lib/systemd/system/
	mkdir -p $(RPMTOP)/welled-$(VERSION)/usr/share/man/man8/
	install -m 755 $(OUTDIR)/welled $(RPMTOP)/welled-$(VERSION)/bin/
	install -m 755 $(OUTDIR)/gelled $(RPMTOP)/welled-$(VERSION)/bin/
	install -m 755 $(OUTDIR)/gelled-ctrl $(RPMTOP)/welled-$(VERSION)/bin/
	install -m 644 ../scripts/welled.path $(RPMTOP)/welled-$(VERSION)/lib/systemd/system/
	install -m 644 ../scripts/welled.service $(RPMTOP)/welled-$(VERSION)/lib/systemd/system/
	install -m 644 ../scripts/gelled.service $(RPMTOP)/welled-$(VERSION)/lib/systemd/system/
	install -m 644 ../scripts/gelled.path $(RPMTOP)/welled-$(VERSION)/lib/systemd/system/
	install -m 644 ../doc/welled.conf $(RPMTOP)/welled-$(VERSION)/etc/
	install -m 644 ../man/welled.8.gz $(RPMTOP)/welled-$(VERSION)/usr/share/man/man8/
	install -m 644 ../man/gelled.8.gz $(RPMTOP)/welled-$(VERSION)/usr/share/man/man8/
	install -m 644 ../man/gelled-ctrl.8.gz $(RPMTOP)/welled-$(VERSION)/usr/share/man/man8/
	tar -C $(RPMTOP) -czf $(RPMTOP)/SOURCES/welled-$(VERSION).tar.gz welled-$(VERSION)
	rm -rf $(RPMTOP)/welled-$(VERSION)
	cp ../contrib/welled.spec $(RPMTOP)/SPECS/
	rpmbuild --define "_topdir $(RPMTOP)" --define "_tmppath $(RPMTOP)/tmp" --define "version $(VERSION)" -bb --target $(RPMARCH) $(RPMTOP)/SPECS/welled.spec

rpm-x86_64-Linux: x86_64-Linux rpm
	mkdir -p ../dist/x86_64-Linux
	cp ../rpmbuild/RPMS/x86_64/welled-$(VERSION)-1*.x86_64.rpm ../dist/x86_64-Linux/
	rm -rf ../rpmbuild

install-gps: gelled gelled-ctrl gelled-gui
	mkdir -p /usr/local/share/welled/pix/
	cp ../pix/gps.png /usr/local/share/welled/pix/gps.png
	cp ../bin/gelled* /usr/local/bin/

