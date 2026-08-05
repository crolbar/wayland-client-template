CC     ?= gcc
DEPS   := wayland-client gbm egl glesv2 libdrm
SRC    := client.c client-wayland.c image.c
CFLAGS +=  -Wall -Wextra \
	$(shell pkg-config --cflags $(DEPS))
LIBS   :=  $(shell pkg-config --libs $(DEPS))

all: client

PRO_XDG_SHELL=$(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
PRO_LINUX_DMABUF_XML = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/linux-dmabuf/linux-dmabuf-v1.xml
PRO=$(PRO_XDG_SHELL) $(PRO_LINUX_DMABUF_XML)
PRO_OUT=xdg-shell-client-protocol.h xdg-shell-client-protocol.c linux-dmabuf-client-protocol.h linux-dmabuf-client-protocol.c

$(PRO_OUT): $(PRO)
	wayland-scanner client-header $(PRO_XDG_SHELL) xdg-shell-client-protocol.h
	wayland-scanner private-code $(PRO_XDG_SHELL) xdg-shell-client-protocol.c
	wayland-scanner client-header $(PRO_LINUX_DMABUF_XML) linux-dmabuf-client-protocol.h
	wayland-scanner private-code $(PRO_LINUX_DMABUF_XML) linux-dmabuf-client-protocol.c

pro: $(PRO_OUT)

client: $(PRO_OUT) $(SRC)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(PRO_OUT) $(LIBS)

run: client
	./client
clean:
	rm -f client

.PHONY: client clean
