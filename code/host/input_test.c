/* Copyright (C) MMVIII - MMXXVI Execute Software.  All rights reserved.
 * SPDX-License-Identifier: MIT */
#include <SDL.h>
#include <assert.h>
#include <stdint.h>

int64_t exec_anomalous_vesper_radeon_input(int wakes);
static unsigned repaints;

int exec_anomalous_vesper_radeon_repaint(void) {
    ++repaints;
    return 1;
}

static void send_event(SDL_Event event) {
    assert(SDL_PushEvent(&event) == 1);
}

static void move(int x, unsigned buttons) {
    send_event((SDL_Event){.motion = {.type = SDL_MOUSEMOTION, .state = buttons, .x = x}});
}

int main(void) {
    assert(SDL_Init(SDL_INIT_EVENTS) == 0);
    send_event((SDL_Event){.window = {.type = SDL_WINDOWEVENT, .event = SDL_WINDOWEVENT_EXPOSED}});
    for (int i = 1; i <= 17; ++i) move(i, 0);
    send_event((SDL_Event){.key = {.type = SDL_KEYDOWN,
        .keysym = {.scancode = SDL_SCANCODE_K, .mod = KMOD_LCTRL}}});
    move(18, 0);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000016);
    assert(repaints == 1);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000017);
    assert(exec_anomalous_vesper_radeon_input(0) == 512 + 37);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000018);

    SDL_Event press = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT, .x = 19}};
    SDL_Event release = {.button = {.type = SDL_MOUSEBUTTONUP, .button = SDL_BUTTON_LEFT, .x = 21}};
    send_event(press);
    send_event((SDL_Event){.window = {.type = SDL_WINDOWEVENT, .event = SDL_WINDOWEVENT_FOCUS_LOST}});
    move(20, SDL_BUTTON_LMASK);
    send_event(release);
    send_event(press);
    move(20, SDL_BUTTON_LMASK);
    send_event(release);
    assert(exec_anomalous_vesper_radeon_input(0) == 2000019);
    assert(exec_anomalous_vesper_radeon_input(0) == -1);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000020);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000021);
    assert(exec_anomalous_vesper_radeon_input(0) == 2000019);
    assert(exec_anomalous_vesper_radeon_input(0) == 2000020);
    assert(exec_anomalous_vesper_radeon_input(0) == 1000021);
    assert(exec_anomalous_vesper_radeon_input(1) == -2);
    SDL_Quit();
    return 0;
}
