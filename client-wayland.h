#pragma once

#include "client.h"
#include "linux-dmabuf-client-protocol.h"
#include "xdg-shell-client-protocol.h"
#include <stdbool.h>
#include <sys/types.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>

struct zwp_linux_dmabuf_feedback_v1_table_entry
{
    uint32_t format;
    uint32_t padding;
    uint64_t modifier;
};

struct client_wayland_state
{
    struct wl_display*                   wl_display;
    struct wl_registry*                  wl_registry;
    struct wl_compositor*                wl_compositor;
    struct wl_surface*                   wl_surface;
    struct xdg_wm_base*                  xdg_wm_base;
    struct xdg_surface*                  xdg_surface;
    struct xdg_toplevel*                 xdg_toplevel;
    struct wl_seat*                      wl_seat;
    struct wl_keyboard*                  wl_keyboard;
    struct wl_egl_window*                wl_egl_window;
    struct zwp_linux_dmabuf_v1*          zwp_linux_dmabuf;
    struct zwp_linux_dmabuf_feedback_v1* zwp_linux_dmabuf_feedback;

    void*                                            table;
    size_t                                           table_size;
    struct zwp_linux_dmabuf_feedback_v1_table_entry* entries;
    dev_t                                            main_device;
    dev_t                                            tranche_target_device;

    int  width, height;
    bool should_close;
};

void
free_wayland(struct client_wayland_state* cws);

struct client_wayland_state*
init_wayland();

void
wl_registry_global(void*               data,
                   struct wl_registry* wl_registry,
                   uint32_t            name,
                   const char*         interface,
                   uint32_t            version);

void
wl_registry_global_remove(void*               data,
                          struct wl_registry* wl_registry,
                          uint32_t            name);

static const struct wl_registry_listener wl_registry_listener = {
    .global        = wl_registry_global,
    .global_remove = wl_registry_global_remove,
};

void
xdg_wm_base_listener_ping(void*               data,
                          struct xdg_wm_base* xdg_wm_base,
                          uint32_t            serial);

static const struct xdg_wm_base_listener xdg_wm_base_listener = {
    .ping = xdg_wm_base_listener_ping,
};

void
xdg_surface_configure(void*               data,
                      struct xdg_surface* xdg_surface,
                      uint32_t            serial);

static const struct xdg_surface_listener xdg_surface_listener = {
    .configure = xdg_surface_configure,
};

void
xdg_toplevel_configure(void*                data,
                       struct xdg_toplevel* xdg_toplevel,
                       int32_t              width,
                       int32_t              height,
                       struct wl_array*     states);

void
xdg_toplevel_close(void* data, struct xdg_toplevel* xdg_toplevel);

void
xdg_toplevel_configure_bounds(void*                data,
                              struct xdg_toplevel* xdg_toplevel,
                              int32_t              width,
                              int32_t              height);

void
xdg_toplevel_wm_capabilities(void*                data,
                             struct xdg_toplevel* xdg_toplevel,
                             struct wl_array*     capabilities);

static const struct xdg_toplevel_listener xdg_toplevel_listener = {
    .configure        = xdg_toplevel_configure,
    .close            = xdg_toplevel_close,
    .configure_bounds = xdg_toplevel_configure_bounds,
    .wm_capabilities  = xdg_toplevel_wm_capabilities,
};

void
wl_keyboard_keymap(void*               data,
                   struct wl_keyboard* wl_keyboard,
                   uint32_t            format,
                   int32_t             fd,
                   uint32_t            size);

void
wl_keyboard_enter(void*               data,
                  struct wl_keyboard* wl_keyboard,
                  uint32_t            serial,
                  struct wl_surface*  surface,
                  struct wl_array*    keys);

void
wl_keyboard_leave(void*               data,
                  struct wl_keyboard* wl_keyboard,
                  uint32_t            serial,
                  struct wl_surface*  surface);

void
wl_keyboard_key(void*               data,
                struct wl_keyboard* wl_keyboard,
                uint32_t            serial,
                uint32_t            time,
                uint32_t            key,
                uint32_t            state);

void
wl_keyboard_modifiers(void*               data,
                      struct wl_keyboard* wl_keyboard,
                      uint32_t            serial,
                      uint32_t            mods_depressed,
                      uint32_t            mods_latched,
                      uint32_t            mods_locked,
                      uint32_t            group);

void
wl_keyboard_repeat_info(void*               data,
                        struct wl_keyboard* wl_keyboard,
                        int32_t             rate,
                        int32_t             delay);

static const struct wl_keyboard_listener wl_keyboard_listener = {
    .keymap      = wl_keyboard_keymap,
    .enter       = wl_keyboard_enter,
    .leave       = wl_keyboard_leave,
    .key         = wl_keyboard_key,
    .modifiers   = wl_keyboard_modifiers,
    .repeat_info = wl_keyboard_repeat_info,
};
