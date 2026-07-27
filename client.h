#pragma once
#include "client-wayland.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdbool.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>

struct client_state
{
    struct client_wayland_state* wl;
    EGLDisplay                   egl_display;
    EGLContext                   egl_context;
    EGLSurface                   egl_surface;
    GLuint                       fbo;
    GLuint                       rbo;
    EGLImageKHR                  egl_image;
    struct wl_buffer*            wl_buffer;
};
