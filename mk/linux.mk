CFILES=$(shell find src/platform/linux/*.c src/*.c)

CFLAGS+=-lwayland-client\
	-lxkbcommon\
	-lcairo\
	-lrt

CFILES+=$(shell find src/platform/linux/wayland/ -name '*.c')

OBJECTS=$(CFILES:.c=.o)

all: $(OBJECTS)
	-mkdir bin
	$(CC)  -o bin/warpd $(OBJECTS) $(CFLAGS)
clean:
	-rm -f $(OBJECTS)
	-rm -rf bin
install:
	mkdir -p $(DESTDIR)$(PREFIX)/share/man/man1/ $(DESTDIR)$(PREFIX)/bin/
	install -m644 files/warpd.1.gz $(DESTDIR)$(PREFIX)/share/man/man1/
	install -m755 bin/warpd $(DESTDIR)$(PREFIX)/bin/
uninstall:
	rm $(DESTDIR)$(PREFIX)/share/man/man1/warpd.1.gz\
		$(DESTDIR)$(PREFIX)/bin/warpd

.PHONY: all clean install uninstall
