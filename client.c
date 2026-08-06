#include "client-wayland.h"
#include "client.h"
#include "image.h"
#include "linux-dmabuf-client-protocol.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#include <assert.h>
#include <drm/drm_fourcc.h>
#include <errno.h> // IWYU pragma: keep
#include <fcntl.h>
#include <gbm.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <xf86drm.h>

#define REFRESH_RATE 120.0

uint64_t
time_get_now_usec()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static GLuint
compile_shader(GLenum type, const char* src)
{
    FILE* fp = fopen(src, "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    rewind(fp);
    char* buffer = calloc(1, size + 1);
    assert(buffer);
    size_t bytesRead  = fread(buffer, 1, size, fp);
    buffer[bytesRead] = '\0';
    fclose(fp);

    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, (const char* const*)(&buffer), NULL);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), NULL, log);
        printf("shader compile error: %s\n", log);
        glDeleteShader(shader);
        return 0;
    }
    free(buffer);
    return shader;
}

int
gl_setup(struct client_state* cs)
{
    GLuint vs = compile_shader(GL_VERTEX_SHADER, "vs.glsl");
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, "fs.glsl");

    cs->program = glCreateProgram();
    glAttachShader(cs->program, vs);
    glAttachShader(cs->program, fs);
    glLinkProgram(cs->program);

    glDetachShader(cs->program, vs);
    glDetachShader(cs->program, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok;
    glGetProgramiv(cs->program, GL_LINK_STATUS, &ok);
    if (ok == GL_FALSE)
        return 0;

    cs->texture_loc  = glGetAttribLocation(cs->program, "u_texture");
    cs->pos          = glGetAttribLocation(cs->program, "pos");
    cs->anim_val_loc = glGetUniformLocation(cs->program, "av");

    const float vertices[] = {
        -1, -1, // top left
        1,  -1, // top right
        -1, 1,  // btm left
        1,  1,  // btm right
    };

    glGenVertexArrays(1, &cs->vao);
    glBindVertexArray(cs->vao);

    GLuint vbo;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(cs->pos);
    glVertexAttribPointer(
      cs->pos, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), NULL);

    glBindVertexArray(0);

    return 0;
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

    if (!eglMakeCurrent(
          cs->egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, cs->egl_context)) {
        printf("eglMakeCurrent failed\n");
        return 1;
    }
    printf("EGL version %d.%d\n", major, minor);
    printf("GL version: %s\n", glGetString(GL_VERSION));

    drmDevice* drm_dev = NULL;
    if (drmGetDeviceFromDevId(cs->wl->main_device, 0, &drm_dev)) {
        printf("failed getting drm device from dev_t\n");
        return 1;
    };

    const char* node_path = NULL;
    if (drm_dev->available_nodes & (1 << DRM_NODE_RENDER)) {
        node_path = drm_dev->nodes[DRM_NODE_RENDER];
    } else {
        node_path = drm_dev->nodes[DRM_NODE_PRIMARY];
    }

    int fd = open(node_path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        printf("failed opening drm device\n");
        return 1;
    }

    struct gbm_device* gbm_dev = gbm_create_device(fd);
    if (!gbm_dev) {
        printf("failed creating gbm dev\n");
        return 1;
    }
    struct gbm_bo* bo = gbm_bo_create(gbm_dev,
                                      cs->wl->width,
                                      cs->wl->height,
                                      GBM_FORMAT_ARGB8888,
                                      GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
    if (!bo) {
        printf("failed creating gbm bo\n");
        return 1;
    }

    // dmabuf
    {
        struct zwp_linux_buffer_params_v1* params =
          zwp_linux_dmabuf_v1_create_params(cs->wl->zwp_linux_dmabuf);
        int      fd       = gbm_bo_get_fd(bo);
        uint32_t format   = gbm_bo_get_format(bo);
        uint32_t stride   = gbm_bo_get_stride(bo);
        uint32_t offset   = gbm_bo_get_offset(bo, 0);
        uint64_t modifier = gbm_bo_get_modifier(bo);
        uint32_t width    = gbm_bo_get_width(bo);
        uint32_t height   = gbm_bo_get_height(bo);

        zwp_linux_buffer_params_v1_add(
          params, fd, 0, offset, stride, modifier >> 32, modifier & 0xffffffff);

        cs->wl_buffer = zwp_linux_buffer_params_v1_create_immed(
          params, width, height, format, 0);
        zwp_linux_buffer_params_v1_destroy(params);
    }

    {

        int      fd       = gbm_bo_get_fd(bo);
        uint32_t stride   = gbm_bo_get_stride(bo);
        uint32_t offset   = gbm_bo_get_offset(bo, 0);
        uint64_t modifier = gbm_bo_get_modifier(bo);
        uint32_t width    = gbm_bo_get_width(bo);
        uint32_t height   = gbm_bo_get_height(bo);
        uint32_t format   = gbm_bo_get_format(bo);

        int    i = 0;
        EGLint attribs[32];

        {
            attribs[i++] = EGL_WIDTH;
            attribs[i++] = width;
            attribs[i++] = EGL_HEIGHT;
            attribs[i++] = height;
            attribs[i++] = EGL_LINUX_DRM_FOURCC_EXT;
            attribs[i++] = format;

            attribs[i++] = EGL_DMA_BUF_PLANE0_FD_EXT;
            attribs[i++] = fd;
            attribs[i++] = EGL_DMA_BUF_PLANE0_OFFSET_EXT;
            attribs[i++] = offset;
            attribs[i++] = EGL_DMA_BUF_PLANE0_PITCH_EXT;
            attribs[i++] = stride;

            if (modifier != DRM_FORMAT_MOD_INVALID) {
                attribs[i++] = EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT;
                attribs[i++] = (EGLint)(modifier & 0xFFFFFFFF);
                attribs[i++] = EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT;
                attribs[i++] = (EGLint)(modifier >> 32);
            }

            attribs[i++] = EGL_NONE;
        }

        PFNEGLCREATEIMAGEKHRPROC eglCreateImageKHR =
          (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
        if (!eglCreateImageKHR) {
            printf("did not found proc address of eglCreateImageKHR\n");
            return 1;
        }
        cs->egl_image = eglCreateImageKHR(cs->egl_display,
                                          EGL_NO_CONTEXT,
                                          EGL_LINUX_DMA_BUF_EXT,
                                          NULL,
                                          attribs);
        if (cs->egl_image == EGL_NO_IMAGE_KHR) {
            printf("failed to create egl image: %x\n", eglGetError());
            return 1;
        }
        close(fd);
    }

    {
        glGenRenderbuffers(1, &cs->rbo);
        glBindRenderbuffer(GL_RENDERBUFFER, cs->rbo);

        PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC
        glEGLImageTargetRenderbufferStorageOE =
          (PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC)eglGetProcAddress(
            "glEGLImageTargetRenderbufferStorageOES");

        glEGLImageTargetRenderbufferStorageOE(GL_RENDERBUFFER,
                                              (GLeglImageOES)cs->egl_image);

        glBindRenderbuffer(GL_RENDERBUFFER, 0);

        glGenFramebuffers(1, &cs->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, cs->fbo);

        glFramebufferRenderbuffer(
          GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, cs->rbo);

        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            printf("glCheckFramebufferStatus failed: %x, status: %x\n",
                   glGetError(),
                   status);
            return 1;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    return 0;
}

void
render(struct client_state* cs)
{
    glViewport(0, 0, cs->wl->width, cs->wl->height);
    glClearColor(0x06 / 255.0f, 0x22 / 255.0f, 0x22 / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(cs->program);

    if (!cs->tex)
        glGenTextures(1, &cs->tex);
    glBindTexture(GL_TEXTURE_2D, cs->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA,
                 gimp_image.width,
                 gimp_image.height,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 gimp_image.pixel_data);

    double val = cs->anim_val;
    if (cs->anim_direction == 2)
        val = 1 - val;
    glUniform1f(cs->anim_val_loc, val);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cs->tex);
    glUniform1i(cs->texture_loc, 0);

    glBindVertexArray(cs->vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

void
anim(struct client_state* cs, float step)
{
    if (step > 0.5)
        step = 0.02;

    cs->anim_val += step;

    if (cs->anim_val >= 1.0)
        cs->anim_val = 1.0;

    render_and_commit(cs);

    if (cs->anim_val == 1.0) {
        cs->anim_direction = 0;
        cs->anim_val       = 0.0;
    }
}

static void
on_frame_done(void* data, struct wl_callback* wl_callback, uint32_t time)
{
    struct client_state* cs  = data;
    uint64_t             now = time_get_now_usec();
    cs->frame_latency        = now - cs->last_frame_time;
    cs->last_frame_time      = now;

    float step = 1 / (cs->anim_duration / (1000.0 / REFRESH_RATE));
    if (cs->anim_direction)
        anim(cs, step);
}
static const struct wl_callback_listener frame_listener = { .done =
                                                              on_frame_done };

void
render_and_commit(struct client_state* cs)
{
    glBindFramebuffer(GL_FRAMEBUFFER, cs->fbo);
    render(cs);
    glFinish();

    struct wl_callback* cb = wl_surface_frame(cs->wl->wl_surface);
    wl_callback_add_listener(cb, &frame_listener, cs);
    wl_surface_attach(cs->wl->wl_surface, cs->wl_buffer, 0, 0);
    wl_surface_damage(cs->wl->wl_surface, 0, 0, cs->wl->width, cs->wl->height);
    wl_surface_set_buffer_scale(cs->wl->wl_surface, 2);
    wl_surface_commit(cs->wl->wl_surface);
}

int
main()
{
    int ret = -1;

    struct client_state* cs = NULL;
    cs                      = calloc(1, sizeof(*cs));
    cs->wl                  = NULL;
    cs->egl_display         = NULL;
    cs->egl_context         = NULL;
    cs->egl_surface         = NULL;
    cs->egl_image           = NULL;
    cs->wl_buffer           = NULL;

    cs->last_frame_time = 0;
    cs->frame_latency   = 0;
    cs->anim_duration   = 1000;
    cs->anim_val        = 0;
    cs->tex             = 0;
    cs->vao             = 0;
    cs->program         = 0;
    cs->texture_loc     = 0;
    cs->anim_val_loc    = 0;
    cs->pos             = 0;
    cs->anim_direction  = 0;

    cs->wl = init_wayland();
    if (!cs->wl)
        goto end;
    wl_keyboard_add_listener(cs->wl->wl_keyboard, &wl_keyboard_listener, cs);

    if (init_egl(cs) != 0) {
        goto end;
    }

    if (gl_setup(cs))
        goto end;

    render_and_commit(cs);

    printf("Spawing client window\n");
    struct pollfd pfds[2];
    pfds[0].fd     = wl_display_get_fd(cs->wl->wl_display);
    pfds[0].events = POLLIN;
    pfds[1].fd     = -1;
    pfds[1].events = POLLIN;

    while (!cs->wl->should_close) {
        while (wl_display_prepare_read(cs->wl->wl_display) != 0)
            wl_display_dispatch_pending(cs->wl->wl_display);
        wl_display_flush(cs->wl->wl_display);

        poll(pfds, 2, -1);

        if (pfds[0].revents & POLLIN) {
            wl_display_read_events(cs->wl->wl_display);
            wl_display_dispatch_pending(cs->wl->wl_display);
        }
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
    // if (cs->wl->wl_egl_window)
    // wl_egl_window_destroy(cs->wl->wl_egl_window);
    if (cs->wl)
        free_wayland(cs->wl);
    if (cs)
        free(cs);
    return ret;
}
