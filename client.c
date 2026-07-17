#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <wayland-egl-core.h>

#include "client-wayland.h"
#include "client.h"

void
render(int width, int height)
{
    glViewport(0, 0, width, height);
    glClearColor(0x66 / 255.0f, 0x22 / 255.0f, 0x22 / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

int
init_egl(struct client_state* cs)
{
    cs->egl_display = eglGetDisplay(cs->wl->wl_display);
    if (cs->egl_display == EGL_NO_DISPLAY) {
        printf("eglGetDisplay failed\n");
        return 1;
    }

    EGLint major, minor;
    if (!eglInitialize(cs->egl_display, &major, &minor)) {
        printf("eglInitialize failed\n");
        return 1;
    }

    if (eglBindAPI(EGL_OPENGL_ES_API) == EGL_FALSE) {
        printf("failed to bind opengl es api: %x\n", eglGetError());
        return 1;
    };

    EGLint    config_attribs[] = { EGL_SURFACE_TYPE,
                                   EGL_WINDOW_BIT,
                                   EGL_RENDERABLE_TYPE,
                                   EGL_OPENGL_BIT,
                                   EGL_RED_SIZE,
                                   8,
                                   EGL_GREEN_SIZE,
                                   8,
                                   EGL_BLUE_SIZE,
                                   8,
                                   EGL_ALPHA_SIZE,
                                   8,
                                   EGL_NONE };
    EGLConfig config;
    EGLint    num_configs;
    if (!eglChooseConfig(
          cs->egl_display, config_attribs, &config, 1, &num_configs) ||
        num_configs < 1) {
        fprintf(stderr, "eglChooseConfig failed\n");
        return 1;
    }

    EGLint attrs[] = {
        EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE,
    };
    cs->egl_context =
      eglCreateContext(cs->egl_display, config, EGL_NO_CONTEXT, attrs);
    if (cs->egl_context == EGL_NO_CONTEXT) {
        printf("failed to create egl context: %x\n", eglGetError());
        return 1;
    }

    cs->wl->wl_egl_window =
      wl_egl_window_create(cs->wl->wl_surface, cs->wl->width, cs->wl->height);
    if (!cs->wl->wl_egl_window) {
        printf("wl_egl_window_create failed\n");
        return 1;
    }

    cs->egl_surface =
      eglCreateWindowSurface(cs->egl_display,
                             config,
                             (EGLNativeWindowType)cs->wl->wl_egl_window,
                             NULL);
    if (cs->egl_surface == EGL_NO_SURFACE) {
        printf("eglCreateWindowSurface failed\n");
        return 1;
    }

    if (!eglMakeCurrent(
          cs->egl_display, cs->egl_surface, cs->egl_surface, cs->egl_context)) {
        printf("eglMakeCurrent failed\n");
        return 1;
    }

    printf("EGL version %d.%d\n", major, minor);
    printf("GL version: %s\n", glGetString(GL_VERSION));

    return 0;
}

int
main()
{
    int ret = -1;

    struct client_state* cs = NULL;
    cs                      = malloc(sizeof(*cs));
    cs->wl                  = NULL;
    cs->egl_display         = NULL;
    cs->egl_context         = NULL;
    cs->egl_surface         = NULL;


    cs->wl = init_wayland();
    if (!cs->wl)
        goto end;

    if (init_egl(cs) != 0) {
        goto end;
    }

    printf("Spawing client window\n");

    while (!cs->wl->should_close) {
        // https://wayland.freedesktop.org/docs/html/apb.html#Client-classwl__display_1a1b0d28cc0bd1a7e16854ec266d0b3c45
        while (wl_display_prepare_read(cs->wl->wl_display) != 0)
            wl_display_dispatch_pending(cs->wl->wl_display);
        wl_display_flush(cs->wl->wl_display);

        wl_display_read_events(cs->wl->wl_display);
        wl_display_dispatch_pending(cs->wl->wl_display);

        render(cs->wl->width, cs->wl->height);
        eglSwapBuffers(cs->egl_display, cs->egl_surface);
    }
    printf("closing..\n");
    ret = 0;
end:
    ret *= -1;

    if (cs->egl_context)
        eglDestroyContext(cs->egl_display, cs->egl_context);
    if (cs->egl_surface)
        eglDestroySurface(cs->egl_display, cs->egl_surface);
    if (cs->egl_display)
        eglTerminate(cs->egl_display);
    if (cs->wl->wl_egl_window)
        wl_egl_window_destroy(cs->wl->wl_egl_window);
    if (cs->wl)
        free_wayland(cs->wl);
    if (cs)
        free(cs);
    return ret;
}
