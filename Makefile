SHELL=/bin/sh
#
# Makefile for Pacifi3D
#

VERSION=0.3

DOCS=doc roms/rom.txt WHATSNEW
SRC=Makefile src makefiles COMPILING
WIN32SDL=SDL.dll README-SDL.txt
export VERSION DOCS SRC WIN32SDL

all:
	@echo "Please specify target:"
	@echo "(For example, type \"make linux\" for a Linux system.)"
	@(cd makefiles && ls -C Makefile* | sed -e 's/Makefile.//g')

.DEFAULT:
	@($(MAKE) -f makefiles/Makefile.$@ )

clean:
	rm -f pacifi3d$(VERSION)-*.tgz
	rm -f pacifi3d$(VERSION)-*.zip
	rm -f pacifi3d$(VERSION)-*.dmg.gz
	@($(MAKE) -f src/Makefile.common clean)



# target to build source package
PACKAGE=pacifi3d$(VERSION)-src.tgz
package:	$(PACKAGE)
$(PACKAGE):	$(DOCS) $(SRC) $(WIN32SDL)
%.tgz:
	tar czvf $@ $^


