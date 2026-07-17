#pragma once
#include "client-wayland.h"
#include <EGL/egl.h>
#include <stdbool.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>

struct client_state
{
    struct client_wayland_state* wl;
    EGLDisplay                   egl_display;
    EGLContext                   egl_context;
    EGLSurface                   egl_surface;
};
