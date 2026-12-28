/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT */
#include <SDL.h>
#include <stdint.h>

int exec_anomalous_vesper_radeon_repaint(void);

/* Physical positions used by the Ny guest, including its extended-key bit. */
static int vesper_key(SDL_Keysym key) {
    static const uint8_t letters[] = {
        30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50,
        49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44
    };
    int scan = key.scancode;
    if (scan >= SDL_SCANCODE_A && scan <= SDL_SCANCODE_Z) {
        scan = letters[scan - SDL_SCANCODE_A];
    } else if (scan >= SDL_SCANCODE_1 && scan <= SDL_SCANCODE_0) {
        scan = scan - SDL_SCANCODE_1 + 2;
    } else {
        switch (scan) {
        case SDL_SCANCODE_ESCAPE: scan = 1; break;
        case SDL_SCANCODE_TAB: scan = 15; break;
        case SDL_SCANCODE_RETURN: scan = 28; break;
        case SDL_SCANCODE_BACKSPACE: scan = 14; break;
        case SDL_SCANCODE_GRAVE: scan = 41; break;
        case SDL_SCANCODE_SLASH: scan = 53; break;
        case SDL_SCANCODE_SPACE: scan = 57; break;
        case SDL_SCANCODE_HOME: scan = 199; break;
        case SDL_SCANCODE_UP: scan = 200; break;
        case SDL_SCANCODE_LEFT: scan = 203; break;
        case SDL_SCANCODE_RIGHT: scan = 205; break;
        case SDL_SCANCODE_DOWN: scan = 208; break;
        case SDL_SCANCODE_DELETE: scan = 211; break;
        default: return 0;
        }
    }
    return scan | ((key.mod & KMOD_SHIFT) ? 256 : 0) |
           ((key.mod & KMOD_CTRL) ? 512 : 0) | ((key.mod & KMOD_ALT) ? 1024 : 0);
}

/* Wake counts are a presentation hint. Each here is one 60 Hz opportunity.
 * Return -3 to close the preview, -2 on idle and -1 to cancel a lost capture. */
int64_t exec_anomalous_vesper_radeon_input(int wakes) {
    static int captured;
    uint64_t deadline = SDL_GetTicks64() + (wakes * 1000 + 59) / 60;
    SDL_Event event;
    for (;;) {
        uint64_t now = SDL_GetTicks64();
        if (wakes && now >= deadline) return -2;
        int timeout = wakes ? (int)(deadline - now) : -1;
        SDL_ClearError();
        if (!SDL_WaitEventTimeout(&event, timeout))
            return wakes && !*SDL_GetError() ? -2 : -4;
        int x, y, down;
        switch (event.type) {
        case SDL_QUIT: return -3;
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_CLOSE) return -3;
            if (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                event.window.event == SDL_WINDOWEVENT_RESTORED ||
                event.window.event == SDL_WINDOWEVENT_SHOWN) {
                if (!exec_anomalous_vesper_radeon_repaint()) return -4;
            }
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                captured = 0;
                return -1;
            }
            continue;
        case SDL_KEYDOWN: {
            if (event.key.repeat) continue;
            int scan = vesper_key(event.key.keysym);
            if (scan) return scan;
            continue;
        }
        case SDL_MOUSEMOTION:
            // Match the guest's bounded motion coalescing. Peek at the
            // queue head so a key, button edge or loss always stays ordered.
            for (int n = 1; n < 16; ++n) {
                SDL_Event next;
                int count = SDL_PeepEvents(&next, 1, SDL_PEEKEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
                if (count < 0) return -4;
                if (!count || next.type != SDL_MOUSEMOTION ||
                    next.motion.state != event.motion.state) break;
                if (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) != 1)
                    return -4;
            }
            x = event.motion.x;
            y = event.motion.y;
            // A button already held when the window gained focus cannot
            // start a new gesture. Wait for a fresh in-window press.
            if (captured && !(event.motion.state & SDL_BUTTON_LMASK)) {
                captured = 0;
                return -1;
            }
            down = captured;
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (event.button.button != SDL_BUTTON_LEFT) continue;
            x = event.button.x;
            y = event.button.y;
            down = event.type == SDL_MOUSEBUTTONDOWN;
            captured = down;
            break;
        default: continue;
        }
        return (1 + down) * 1000000 + SDL_clamp(y, 0, 767) * 1024 + SDL_clamp(x, 0, 1023);
    }
}
