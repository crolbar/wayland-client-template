#include "client-wayland.h"
#include "client.h"
#include "xdg-shell-client-protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-egl-core.h>

void
free_wayland(struct client_wayland_state* cws)
{
    if (cws->xdg_toplevel)
        xdg_toplevel_destroy(cws->xdg_toplevel);
    if (cws->xdg_surface)
        xdg_surface_destroy(cws->xdg_surface);
    if (cws->wl_surface)
        wl_surface_destroy(cws->wl_surface);
    if (cws->xdg_wm_base)
        xdg_wm_base_destroy(cws->xdg_wm_base);
    if (cws->wl_compositor)
        wl_compositor_destroy(cws->wl_compositor);
    if (cws->wl_registry)
        wl_registry_destroy(cws->wl_registry);
    if (cws->wl_display)
        wl_display_disconnect(cws->wl_display);
    if (cws)
        free(cws);
}

/* ======== wl_registry ======== */

void
wl_registry_global(void*               data,
                   struct wl_registry* wl_registry,
                   uint32_t            name,
                   const char*         interface,
                   uint32_t            version)
{
    (void)version;
    struct client_wayland_state* cws = data;
    if (strcmp(interface, "wl_compositor") == 0) {
        cws->wl_compositor =
          wl_registry_bind(wl_registry, name, &wl_compositor_interface, 1);

    } else if (strcmp(interface, "xdg_wm_base") == 0) {
        cws->xdg_wm_base =
          wl_registry_bind(wl_registry, name, &xdg_wm_base_interface, 1);
    }
}

void
wl_registry_global_remove(void*               data,
                          struct wl_registry* wl_registry,
                          uint32_t            name)
{
    (void)data;
    (void)wl_registry;
    (void)name;
}

/* ======== xdg_wm_base  ======== */

void
xdg_wm_base_listener_ping(void*               data,
                          struct xdg_wm_base* xdg_wm_base,
                          uint32_t            serial)
{
    (void)data;
    xdg_wm_base_pong(xdg_wm_base, serial);
}

/* ======== xdg_surface  ======== */

void
xdg_surface_configure(void*               data,
                      struct xdg_surface* xdg_surface,
                      uint32_t            serial)
{
    (void)data;
    xdg_surface_ack_configure(xdg_surface, serial);
}

/* ======== xdg_toplevel  ======== */

void
xdg_toplevel_configure(void*                data,
                       struct xdg_toplevel* xdg_toplevel,
                       int32_t              width,
                       int32_t              height,
                       struct wl_array*     states)
{
    (void)states;
    (void)xdg_toplevel;
    struct client_wayland_state* cws = data;

    if (width > 0 && height > 0) {
        cws->width  = width;
        cws->height = height;
        if (cws->wl_egl_window)
            wl_egl_window_resize(cws->wl_egl_window, width, height, 0, 0);
    }
}

void
xdg_toplevel_close(void* data, struct xdg_toplevel* xdg_toplevel)
{
    (void)xdg_toplevel;
    struct client_wayland_state* cws = data;
    cws->should_close                = true;
}

void
xdg_toplevel_configure_bounds(void*                data,
                              struct xdg_toplevel* xdg_toplevel,
                              int32_t              width,
                              int32_t              height)
{
    (void)data, (void)xdg_toplevel, (void)width, (void)height;
}

void
xdg_toplevel_wm_capabilities(void*                data,
                             struct xdg_toplevel* xdg_toplevel,
                             struct wl_array*     capabilities)
{
    (void)data, (void)xdg_toplevel, (void)capabilities;
}

struct client_wayland_state*
init_wayland()
{
    struct client_wayland_state* cws = NULL;
    cws                              = malloc(sizeof(*cws));
    if (!cws)
        goto fail;
    cws->wl_display    = NULL;
    cws->wl_compositor = NULL;
    cws->wl_registry   = NULL;
    cws->wl_compositor = NULL;
    cws->xdg_wm_base   = NULL;
    cws->xdg_surface   = NULL;
    cws->xdg_toplevel  = NULL;
    cws->wl_egl_window = NULL;
    cws->width         = 300;
    cws->height        = 300;
    cws->should_close  = false;

    cws->wl_display = wl_display_connect(NULL);
    if (!cws->wl_display) {
        printf("failed connecting to display\n");
        goto fail;
    }

    cws->wl_registry = wl_display_get_registry(cws->wl_display);
    if (!cws->wl_registry) {
        printf("failed to get wl_registry\n");
        goto fail;
    }
    wl_registry_add_listener(cws->wl_registry, &wl_registry_listener, cws);
    wl_display_roundtrip(cws->wl_display);

    if (!cws->wl_compositor) {
        printf("failed to get wl_compositor\n");
        goto fail;
    }
    if (!cws->xdg_wm_base) {
        printf("failed to get xdg_wm_base\n");
        goto fail;
    }
    xdg_wm_base_add_listener(cws->xdg_wm_base, &xdg_wm_base_listener, cws);
    cws->wl_surface = wl_compositor_create_surface(cws->wl_compositor);

    cws->xdg_surface =
      xdg_wm_base_get_xdg_surface(cws->xdg_wm_base, cws->wl_surface);
    xdg_surface_add_listener(cws->xdg_surface, &xdg_surface_listener, cws);

    cws->xdg_toplevel = xdg_surface_get_toplevel(cws->xdg_surface);
    xdg_toplevel_add_listener(cws->xdg_toplevel, &xdg_toplevel_listener, cws);

    xdg_toplevel_set_title(cws->xdg_toplevel, "client-wayland");

    wl_surface_commit(cws->wl_surface);

    return cws;
fail:
    free_wayland(cws);
    return NULL;
}
