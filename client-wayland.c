#include "client-wayland.h"
#include "client.h"
#include "image.h"
#include "linux-dmabuf-client-protocol.h"
#include "xdg-shell-client-protocol.h"
#include <fcntl.h>
#include <gbm.h>
#include <linux/input-event-codes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>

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
          wl_registry_bind(wl_registry, name, &wl_compositor_interface, 3);

    } else if (strcmp(interface, "xdg_wm_base") == 0) {
        cws->xdg_wm_base =
          wl_registry_bind(wl_registry, name, &xdg_wm_base_interface, 1);

    } else if (strcmp(interface, "zwp_linux_dmabuf_v1") == 0) {
        cws->zwp_linux_dmabuf = wl_registry_bind(
          wl_registry, name, &zwp_linux_dmabuf_v1_interface, 5);

    } else if (strcmp(interface, "wl_seat") == 0) {
        cws->wl_seat =
          wl_registry_bind(wl_registry, name, &wl_seat_interface, 9);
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
        // cws->width  = width;
        // cws->height = height;
        // if (cws->wl_egl_window)
        // wl_egl_window_resize(cws->wl_egl_window, width, height, 0, 0);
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

static void
print_device(const char* name, dev_t dev)
{
    printf("%s: major=%lul (0x%llx)\n",
           name,
           (unsigned long)dev,
           (unsigned long long)dev);
}

static void
feedback_main_device(void*                                data,
                     struct zwp_linux_dmabuf_feedback_v1* feedback,
                     struct wl_array*                     device)
{
    (void)data, (void)feedback;
    struct client_wayland_state* cws = data;

    memcpy(&cws->main_device, device->data, sizeof(dev_t));

    print_device("main_device", cws->main_device);
}

static void
feedback_format_table(void*                                data,
                      struct zwp_linux_dmabuf_feedback_v1* feedback,
                      int32_t                              fd,
                      uint32_t                             size)
{
    (void)feedback;
    struct client_wayland_state* cws = data;

    cws->table_size = size;

    cws->table = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);

    close(fd);

    if (cws->table == MAP_FAILED) {
        perror("mmap");
        cws->table = NULL;
        return;
    }

    cws->entries = cws->table;

    printf("format_table: %u bytes (%zu entries)\n",
           size,
           size / sizeof(*cws->entries));
}

static void
feedback_tranche_target_device(void*                                data,
                               struct zwp_linux_dmabuf_feedback_v1* feedback,
                               struct wl_array*                     device)
{
    (void)feedback;
    struct client_wayland_state* cws = data;

    memcpy(&cws->tranche_target_device, device->data, sizeof(dev_t));

    print_device("tranche_target_device", cws->tranche_target_device);
}

static void
feedback_tranche_flags(void*                                data,
                       struct zwp_linux_dmabuf_feedback_v1* feedback,
                       uint32_t                             flags)
{
    (void)data, (void)feedback;
    printf("tranche_flags: 0x%x\n", flags);
}

static void
feedback_tranche_formats(void*                                data,
                         struct zwp_linux_dmabuf_feedback_v1* feedback,
                         struct wl_array*                     indices)
{
    (void)feedback;
    (void)data;
    // struct client_wayland_state* cws = data;

    // uint16_t* idx;
    // printf("formats:\n");
    // wl_array_for_each(idx, indices)
    // {
    //     if (*idx >= cws->table_size / sizeof(*cws->entries)) {
    //         printf("  invalid index %u\n", *idx);
    //         continue;
    //     }

    //     struct zwp_linux_dmabuf_feedback_v1_table_entry* e =
    //       &cws->entries[*idx];

    //     printf("  index=%u format=0x%08x modifier=0x%016" PRIx64 "\n",
    //            *idx,
    //            e->format,
    //            e->modifier);
    // }
}

static void
feedback_tranche_done(void* data, struct zwp_linux_dmabuf_feedback_v1* feedback)
{
    (void)data, (void)feedback;
}

static void
feedback_done(void* data, struct zwp_linux_dmabuf_feedback_v1* feedback)
{
    (void)data, (void)feedback;
}

void
wl_keyboard_keymap(void*               data,
                   struct wl_keyboard* wl_keyboard,
                   uint32_t            format,
                   int32_t             fd,
                   uint32_t            size)
{
}
void
wl_keyboard_enter(void*               data,
                  struct wl_keyboard* wl_keyboard,
                  uint32_t            serial,
                  struct wl_surface*  surface,
                  struct wl_array*    keys)
{
}
void
wl_keyboard_leave(void*               data,
                  struct wl_keyboard* wl_keyboard,
                  uint32_t            serial,
                  struct wl_surface*  surface)
{
}

static int t = 1;
void
wl_keyboard_key(void*               data,
                struct wl_keyboard* wl_keyboard,
                uint32_t            serial,
                uint32_t            time,
                uint32_t            key,
                uint32_t            state)
{
    struct client_state* cs = data;

    if (key == KEY_SPACE && state) {
        t = !t;

        cs->anim_direction = t + 1;
        render_and_commit(cs);
    }
}
void
wl_keyboard_modifiers(void*               data,
                      struct wl_keyboard* wl_keyboard,
                      uint32_t            serial,
                      uint32_t            mods_depressed,
                      uint32_t            mods_latched,
                      uint32_t            mods_locked,
                      uint32_t            group)
{
}
void
wl_keyboard_repeat_info(void*               data,
                        struct wl_keyboard* wl_keyboard,
                        int32_t             rate,
                        int32_t             delay)
{
}

const struct zwp_linux_dmabuf_feedback_v1_listener feedback_listener = {
    .done                  = feedback_done,
    .format_table          = feedback_format_table,
    .main_device           = feedback_main_device,
    .tranche_done          = feedback_tranche_done,
    .tranche_target_device = feedback_tranche_target_device,
    .tranche_formats       = feedback_tranche_formats,
    .tranche_flags         = feedback_tranche_flags,
};

struct client_wayland_state*
init_wayland()
{
    struct client_wayland_state* cws = NULL;
    cws                              = malloc(sizeof(*cws));
    if (!cws)
        goto fail;
    cws->wl_display                = NULL;
    cws->wl_compositor             = NULL;
    cws->wl_registry               = NULL;
    cws->wl_compositor             = NULL;
    cws->xdg_wm_base               = NULL;
    cws->xdg_surface               = NULL;
    cws->xdg_toplevel              = NULL;
    cws->zwp_linux_dmabuf          = NULL;
    cws->zwp_linux_dmabuf_feedback = NULL;
    cws->wl_egl_window             = NULL;
    // cws->width                     = 1920;
    // cws->height                    = 1080;
    // cws->width                     = 3840;
    // cws->height                    = 2160;
    cws->width        = gimp_image.width;
    cws->height       = gimp_image.height;
    cws->should_close = false;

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
        printf("failed to get global wl_compositor\n");
        goto fail;
    }
    if (!cws->xdg_wm_base) {
        printf("failed to get global xdg_wm_base\n");
        goto fail;
    }
    if (!cws->zwp_linux_dmabuf) {
        printf("failed to get global zwp_linux_dmabuf\n");
        goto fail;
    }
    if (!cws->wl_seat) {
        printf("failed to get global wl_seat\n");
        goto fail;
    }

    cws->wl_keyboard = wl_seat_get_keyboard(cws->wl_seat);

    xdg_wm_base_add_listener(cws->xdg_wm_base, &xdg_wm_base_listener, cws);
    cws->wl_surface = wl_compositor_create_surface(cws->wl_compositor);

    cws->xdg_surface =
      xdg_wm_base_get_xdg_surface(cws->xdg_wm_base, cws->wl_surface);
    xdg_surface_add_listener(cws->xdg_surface, &xdg_surface_listener, cws);

    cws->xdg_toplevel = xdg_surface_get_toplevel(cws->xdg_surface);
    xdg_toplevel_add_listener(cws->xdg_toplevel, &xdg_toplevel_listener, cws);

    xdg_toplevel_set_title(cws->xdg_toplevel, "client-wayland");

    cws->zwp_linux_dmabuf_feedback =
      zwp_linux_dmabuf_v1_get_default_feedback(cws->zwp_linux_dmabuf);

    zwp_linux_dmabuf_feedback_v1_add_listener(
      cws->zwp_linux_dmabuf_feedback, &feedback_listener, cws);

    wl_surface_commit(cws->wl_surface);

    wl_display_roundtrip(cws->wl_display);
    return cws;
fail:
    free_wayland(cws);
    return NULL;
}
