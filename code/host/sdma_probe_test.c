/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Link just the probe's cleanup code and three fake libepoxy entry points.
 * No display, renderer or guest is required.
 */
#include <assert.h>
#define main unused_probe_main
#include "device.c"
#undef main

static unsigned calls, failures;

static EGLBoolean unbind(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx) {
    assert(dpy == device.display && !draw && !read && !ctx && calls == 0);
    ++calls;
    return !(failures & 1);
}

static EGLBoolean destroy(EGLDisplay dpy, EGLContext ctx) {
    assert(dpy == device.display && ctx == device.context && calls == 1);
    ++calls;
    return !(failures & 2);
}

static EGLBoolean terminate(EGLDisplay dpy) {
    assert(dpy == device.display && calls == 2);
    ++calls;
    return !(failures & 4);
}

EGLBoolean (*epoxy_eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext) = unbind;
EGLBoolean (*epoxy_eglDestroyContext)(EGLDisplay, EGLContext) = destroy;
EGLBoolean (*epoxy_eglTerminate)(EGLDisplay) = terminate;

int main(void) {
    device.display = (EGLDisplay)&device.display;
    device.context = (EGLContext)&device.context;
    for (failures = 0; failures < 8; ++failures) {
        for (int status = 0; status <= 3; status += 3) {
            calls = 0;
            assert(radeon_sdma_probe_finish(status) == (failures ? 1 : status));
            assert(calls == 3);
        }
    }
    return 0;
}
