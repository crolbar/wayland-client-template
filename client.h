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

    uint64_t last_frame_time;
    uint64_t frame_latency; // time between frames

    float anim_duration; // ms
    float anim_val;

    GLuint tex;
    GLuint vao;
    GLuint program;
    GLuint texture_loc;
    GLuint anim_val_loc;
    GLuint pos;

    /*
        0: stop
        1: forward
        2: backwards
    */
    int anim_direction;
};

void
render_and_commit(struct client_state* cs);
