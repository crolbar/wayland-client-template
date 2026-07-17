CC     ?= gcc
DEPS   := wayland-client wayland-egl egl glesv2
SRC    := client.c client-wayland.c
CFLAGS +=  -Wall -Wextra \
	$(shell pkg-config --cflags $(DEPS))
LIBS   :=  -lm \
	$(shell pkg-config --libs $(DEPS))

all: client

PRO_XDG_SHELL=$(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
PRO=$(PRO_XDG_SHELL)
PRO_OUT=xdg-shell-client-protocol.h xdg-shell-client-protocol.c

$(PRO_OUT): $(PRO)
	wayland-scanner client-header $(PRO_XDG_SHELL) xdg-shell-client-protocol.h
	wayland-scanner private-code $(PRO_XDG_SHELL) xdg-shell-client-protocol.c
pro: $(PRO_OUT)

client: $(PRO_OUT) $(SRC)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(PRO_OUT) $(LIBS)

clean:
	rm -f client

.PHONY: client clean
