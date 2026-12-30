/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Private host transport for one Vesper qualification session. The calling
 * thread owns the context, submits complete packets and polls SDL itself.
 */
#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef VESPER_SDMA
#include "sdma.h"
#include <stdlib.h>
#include <unistd.h>
// libepoxy may predate EGL_EXT_device_drm_render_node.
#ifndef EGL_DRM_RENDER_NODE_FILE_EXT
#define EGL_DRM_RENDER_NODE_FILE_EXT 0x3377
#endif
#endif

enum {
    width = 1024, height = 768, frame_bytes = width * height * sizeof(uint32_t),
    tile_count_max = 64 * 48, command_count_max = 1792, mask_count_max = command_count_max * 104 * 144,
    commands_slot = 0, tiles_slot, masks_slot, output_slot, backdrop_slot, roots_slot,
    horizontal_slot, buffer_count
};

static struct {
    EGLDisplay display;
    EGLContext context;
    int video, restore_cursor;
    SDL_Window *window;
    SDL_GLContext window_context;
    GLuint paint, blur, buffer[buffer_count], texture, framebuffer;
    size_t mask_count;
    int ready, has_frame, queue_rgb;
} device;

static int radeon_context_headless(void) {
    if (!epoxy_has_egl() ||
        !epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_MESA_platform_surfaceless") ||
        !epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_platform_base")) {
        fprintf(stderr, "Vesper Radeon requires surfaceless EGL on this host\n");
        return 0;
    }
    device.display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    const EGLint config_attributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE
    };
    const EGLint context_attributes[] = {
        EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5,
        EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE
    };
    EGLConfig config;
    EGLint count;
    if (!device.display || !eglInitialize(device.display, NULL, NULL) ||
        !eglBindAPI(EGL_OPENGL_API) ||
        !eglChooseConfig(device.display, config_attributes, &config, 1, &count) || !count)
        return 0;
    device.context = eglCreateContext(device.display, config, EGL_NO_CONTEXT, context_attributes);
    return device.context &&
        eglMakeCurrent(device.display, EGL_NO_SURFACE, EGL_NO_SURFACE, device.context);
}

static int radeon_context_window(void) {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) return 0;
    device.video = 1;
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4) ||
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5) ||
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) ||
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1))
        return 0;
    device.window = SDL_CreateWindow("Anomalous Uniscreen | Vesper Radeon",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!device.window) return 0;
    device.window_context = SDL_GL_CreateContext(device.window);
    if (!device.window_context) return 0;
    SDL_GL_SetSwapInterval(1);
    // The Ny scene already contains the guest pointer.
    device.restore_cursor = SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE;
    SDL_ShowCursor(SDL_DISABLE);
    return 1;
}

static int radeon_gl_ok(const char *stage) {
    GLenum error = glGetError();
    if (error == GL_NO_ERROR) return 1;
    device.mask_count = 0;
    fprintf(stderr, "Vesper Radeon %s failed (GL 0x%x)\n", stage, error);
    return 0;
}

static GLuint radeon_program(const char *name, const char *source) {
    GLuint program = glCreateShaderProgramv(GL_COMPUTE_SHADER, 1, &source);
    GLint linked = 0;
    if (program) glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[4096] = {0};
        if (program) glGetProgramInfoLog(program, sizeof(log), NULL, log);
        fprintf(stderr, "Vesper Radeon failed to build %s\n%s\n", name, log);
        return 0;
    }
    return program;
}

static int radeon_device_check(int allow_software) {
    const char *vendor = (const char *)glGetString(GL_VENDOR);
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    if (!vendor || !renderer) return 0;
    int radeon = (strstr(vendor, "AMD") || strstr(vendor, "ATI Technologies")) &&
        strstr(renderer, "Radeon");
    int software = strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe") ||
        strstr(renderer, "Software Rasterizer") || strstr(renderer, "swrast");
    fprintf(stderr, "Vesper GL vendor=%s renderer=%s backend=%s\n",
        vendor, renderer, software ? "software" : radeon ? "radeon" : "unknown");
    if (software ? !allow_software : !radeon) {
        fprintf(stderr, "Vesper Radeon requires an AMD Radeon renderer\n");
        return 0;
    }
    if (!epoxy_is_desktop_gl() || epoxy_gl_version() < 45 ||
        !epoxy_has_gl_extension("GL_ARB_gpu_shader_int64")) {
        fprintf(stderr, "Vesper Radeon requires OpenGL 4.5 and GL_ARB_gpu_shader_int64\n");
        return 0;
    }
    return software ? 2 : 1;
}

static int radeon_context_release(void) {
    // Every GL object belongs to this single, unshared context. Destroying it
    // also releases partial allocations after setup or compilation failures.
    int clean = 1;
    if (device.display) {
        if (device.context) {
            if (!eglMakeCurrent(device.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT)) clean = 0;
            if (!eglDestroyContext(device.display, device.context)) clean = 0;
        }
        if (!eglTerminate(device.display)) clean = 0;
    }
    return clean;
}

void exec_anomalous_vesper_radeon_close(void) {
    radeon_context_release();
#ifdef VESPER_SDMA
    exec_anomalous_vesper_radeon_sdma_close();
#endif
    if (device.restore_cursor) SDL_ShowCursor(SDL_ENABLE);
    if (device.window_context) SDL_GL_DeleteContext(device.window_context);
    if (device.window) SDL_DestroyWindow(device.window);
    if (device.video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    memset(&device, 0, sizeof(device));
}

static void radeon_gradient_tables(const uint32_t *roots) {
    // Align the paired low and high words after the 193 Q15 roots.
    // ceil(2^52 / r^2) is constant across all pixels with that radius.
    uint32_t tables[194 + 2 * 4096] = {0};
    memcpy(tables, roots, 193 * sizeof(*roots));
    for (uint32_t r = 1; r <= 4096; ++r) {
        uint64_t reciprocal = 1 + ((UINT64_C(1) << 52) - 1) / (r * r);
        size_t offset = 194 + 2 * (r - 1);
        tables[offset] = (uint32_t)reciprocal;
        tables[offset + 1] = (uint32_t)(reciprocal >> 32);
    }
    glNamedBufferStorage(device.buffer[roots_slot], sizeof(tables), tables, 0);
}

#ifdef VESPER_SDMA
static const char *radeon_sdma_node(void) {
    EGLAttrib handle = 0;
    if (!epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_device_query") ||
        !epoxy_has_gl_extension("GL_EXT_memory_object_fd") ||
        !epoxy_has_gl_extension("GL_EXT_memory_object") ||
        !eglQueryDisplayAttribEXT(device.display, EGL_DEVICE_EXT, &handle) || !handle) return NULL;
    return eglQueryDeviceStringEXT((EGLDeviceEXT)handle, EGL_DRM_RENDER_NODE_FILE_EXT);
}

#ifdef VESPER_SDMA_PROBE
static int radeon_sdma_probe_finish(int status) {
    if (!radeon_context_release()) {
        fprintf(stderr, "Vesper SDMA profile failed reason=egl_teardown\n");
        return 1;
    }
    return status;
}

// Separate, single-purpose process. Never initialize the desktop renderer,
// map a queue or submit test copies just to inspect the active EGL device.
int main(int argc, char **argv) {
    (void)argv;
    if (argc != 1) return 2;
    int status = 1;
    if (radeon_context_headless() && radeon_device_check(0) == 1) {
        const char *node = radeon_sdma_node();
        int result = exec_anomalous_vesper_radeon_sdma_probe(node);
        if (result == 1) status = 0;
        if (result == 0) status = 3;
    }
    status = radeon_sdma_probe_finish(status);
    fprintf(stderr, "Vesper SDMA preflight %s\n",
            status == 0 ? "eligible" : status == 3 ? "refused" : "failed");
    return status;
}
#endif

static int radeon_sdma_output(void) {
    const char *node = radeon_sdma_node();
#ifdef VESPER_SDMA_VA
    int fd = exec_anomalous_vesper_radeon_sdma_open_va(node, frame_bytes);
#else
    int fd = exec_anomalous_vesper_radeon_sdma_open(node, frame_bytes);
#endif
    if (fd < 0) return 0;
    GLuint memory = 0;
    glCreateMemoryObjectsEXT(1, &memory);
    if (!memory || !radeon_gl_ok("create external storage")) {
        close(fd);
        return 0;
    }
    glImportMemoryFdEXT(memory, frame_bytes, GL_HANDLE_TYPE_OPAQUE_FD_EXT, fd);
    if (!radeon_gl_ok("import SDMA source")) {
        close(fd);
        glDeleteMemoryObjectsEXT(1, &memory);
        return 0;
    }
    // GL has consumed the fd. The immutable buffer retains the storage.
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, device.buffer[output_slot]);
    glBufferStorageMemEXT(GL_SHADER_STORAGE_BUFFER, frame_bytes, memory, 0);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    glDeleteMemoryObjectsEXT(1, &memory);
    return radeon_gl_ok("bind SDMA source");
}

static int radeon_sdma_readback(uint32_t *pixels) {
    // Complete the producer before SDMA reads the exported linear buffer.
    // The host submits only one scene at a time and waits before reusing it.
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
    GLsync done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!done) return 0;
    GLenum state = glClientWaitSync(done, GL_SYNC_FLUSH_COMMANDS_BIT, UINT64_C(250000000));
    glDeleteSync(done);
    if ((state != GL_ALREADY_SIGNALED && state != GL_CONDITION_SATISFIED) ||
        !radeon_gl_ok("wait for compute")) return 0;
    return exec_anomalous_vesper_radeon_sdma_copy(pixels, frame_bytes);
}

// Never advertise an unproven output binding. Two different full-buffer
// clears also catch stale reuse of the previous destination.
static int radeon_sdma_check(void) {
    uint32_t *pixels = malloc(frame_bytes);
    if (!pixels) return 0;
    int valid = 1;
    for (unsigned pass = 0; valid && pass < 2; ++pass) {
        uint32_t marker = pass ? 0xcade103c : 0x4106da7b;
        glClearNamedBufferData(device.buffer[output_slot], GL_R32UI, GL_RED_INTEGER,
                               GL_UNSIGNED_INT, &marker);
        valid = radeon_sdma_readback(pixels);
        for (unsigned i = 0; valid && i < width * height; ++i)
            valid = pixels[i] == marker;
    }
    free(pixels);
    if (valid) fprintf(stderr, "Vesper SDMA 6.1.1 ready, two full copies verified\n");
    return valid;
}
#endif

// A successful open reports 1 for Radeon, 2 for explicit software comparison.
int exec_anomalous_vesper_radeon_open(const char *paint_source, const char *blur_source,
                                      const uint32_t *roots, int window, int allow_software,
                                      int queue_rgb) {
#ifdef VESPER_SDMA
    if (window || allow_software || !queue_rgb) return 0;
#endif
    if (device.ready || !paint_source || !blur_source || !roots || (window && queue_rgb)) return 0;
    device.queue_rgb = queue_rgb;
    if (window ? !radeon_context_window() : !radeon_context_headless()) {
        if (window) fprintf(stderr, "Vesper Radeon SDL failed (%s)\n", SDL_GetError());
        else if (epoxy_has_egl())
            fprintf(stderr, "Vesper Radeon headless context failed (EGL 0x%x)\n", eglGetError());
        goto fail;
    }
    int backend = radeon_device_check(allow_software);
    if (!backend) goto fail;
    device.paint = radeon_program("paint.comp", paint_source);
    device.blur = radeon_program("blur.comp", blur_source);
    if (!device.paint || !device.blur) goto fail;

    glCreateBuffers(buffer_count, device.buffer);
    radeon_gradient_tables(roots);
#ifdef VESPER_SDMA
    if (!radeon_sdma_output() || !radeon_sdma_check()) goto fail;
#else
    glNamedBufferStorage(device.buffer[output_slot], frame_bytes, NULL, 0);
#endif
    glNamedBufferStorage(device.buffer[backdrop_slot], frame_bytes, NULL, 0);
    glNamedBufferStorage(device.buffer[horizontal_slot], frame_bytes / 2, NULL, 0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, roots_slot, device.buffer[roots_slot]);
    if (window) {
        glCreateTextures(GL_TEXTURE_2D, 1, &device.texture);
        glTextureStorage2D(device.texture, 1, GL_RGBA8, width, height);
        glCreateFramebuffers(1, &device.framebuffer);
        glNamedFramebufferTexture(device.framebuffer, GL_COLOR_ATTACHMENT0, device.texture, 0);
        if (glCheckNamedFramebufferStatus(device.framebuffer, GL_READ_FRAMEBUFFER) !=
            GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "Vesper Radeon presentation framebuffer incomplete\n");
            goto fail;
        }
    }
    if (!radeon_gl_ok("setup")) goto fail;
    if (queue_rgb) fprintf(stderr, "Vesper queue final paint packs RGB8\n");
    device.ready = 1;
    return backend;

fail:
    exec_anomalous_vesper_radeon_close();
    return 0;
}

static void radeon_upload(unsigned slot, const uint32_t *data, size_t count) {
    // Empty command and glyph lists still need nonzero bound storage.
    glNamedBufferData(device.buffer[slot], (count ? count : 1) * sizeof(*data),
                      count ? data : NULL, GL_STREAM_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, slot, device.buffer[slot]);
}

static void radeon_dispatch(GLuint program, unsigned src, unsigned dst, unsigned groups_x) {
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, backdrop_slot, device.buffer[src]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, output_slot, device.buffer[dst]);
    glUseProgram(program);
    glDispatchCompute(groups_x, 48, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

static void radeon_paint(unsigned first, unsigned end, unsigned queue_rgb) {
    glProgramUniform1ui(device.paint, 0, first);
    glProgramUniform1ui(device.paint, 1, end);
    glProgramUniform1ui(device.paint, 2, queue_rgb);
    radeon_dispatch(device.paint, backdrop_slot, output_slot, 64);
}

// Expose and restore events reuse the completed texture. No display list or
// compute work is needed. Flip the guest's top-first rows during the blit.
int exec_anomalous_vesper_radeon_repaint(void) {
    if (!device.ready || !device.window || !device.has_frame) return 0;
    int w, h;
    SDL_GL_GetDrawableSize(device.window, &w, &h);
    glBlitNamedFramebuffer(device.framebuffer, 0, 0, 0, width, height,
                           0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (!radeon_gl_ok("blit")) return 0;
    SDL_GL_SwapWindow(device.window);
    return 1;
}

static int radeon_present(void) {
    // The GL unpack buffer is the shader result itself.
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, device.buffer[output_slot]);
    glTextureSubImage2D(device.texture, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    device.has_frame = radeon_gl_ok("texture transfer");
    if (!device.has_frame) return 0;
    if (SDL_GetWindowFlags(device.window) & SDL_WINDOW_HIDDEN) SDL_ShowWindow(device.window);
    return exec_anomalous_vesper_radeon_repaint();
}

int exec_anomalous_vesper_radeon_draw(const uint32_t *commands, size_t command_count,
                                      const uint32_t *tiles, size_t tile_count,
                                      const uint32_t *masks, size_t mask_count,
                                      unsigned blur, uint32_t *readback) {
    if (!device.ready || (!readback && !device.window) || blur > 24 ||
        command_count > command_count_max || (command_count && !commands) ||
        mask_count > mask_count_max || (mask_count && !masks && mask_count != device.mask_count) ||
        !tiles || tile_count < tile_count_max + 1 ||
        tile_count > tile_count_max + 1 + tile_count_max * command_count)
        return 0;

    radeon_upload(commands_slot, commands, command_count * 16);
    radeon_upload(tiles_slot, tiles, tile_count);
    // A null pointer with a nonzero length requests the previous upload.
    // The caller tracks glyph identity. Zero length retires the binding.
    if (masks || !mask_count) radeon_upload(masks_slot, masks, mask_count);
    if (!radeon_gl_ok("packet upload")) return 0;
    device.mask_count = mask_count;
    if (blur) {
        radeon_paint(0, blur, 0);
        glProgramUniform1ui(device.blur, 0, 0);
        radeon_dispatch(device.blur, output_slot, horizontal_slot, 32);
        glProgramUniform1ui(device.blur, 0, 1);
        radeon_dispatch(device.blur, horizontal_slot, backdrop_slot, 32);
    }
    radeon_paint(blur, 25, device.queue_rgb);
    glMemoryBarrier(GL_PIXEL_BUFFER_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
#ifdef VESPER_SDMA
    if (!radeon_sdma_readback(readback)) return 0;
#else
    if (readback) glGetNamedBufferSubData(device.buffer[output_slot], 0, frame_bytes, readback);
#endif
    if (!radeon_gl_ok("composition")) return 0;
    return !device.window || radeon_present();
}
