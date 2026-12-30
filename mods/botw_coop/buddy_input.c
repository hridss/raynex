// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "buddy_input.h"
#include <pthread.h>
#include <time.h>

enum { CONFIRM = 1, BACK = 2, TOGGLE = 4, ROOM_KEYS = 256 | 512 };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    int ready, open, disabled, drawn_menu, cancellable;
    uint64_t prev, hidden, closing;
    coop_hud live;
    coop_buddy_request hover, queued;
} ui;

static int same_page(const coop_hud *h) {
    return h->owner && h->owner == ui.live.owner && h->room && h->room == ui.live.room &&
           h->area && h->area == ui.live.area && h->full_map == ui.live.full_map;
}

// 只核对身份，不用尚未上屏的光标重新选人。
static int present(const coop_buddy_request *q) {
    if (!ui.live.full_map || q->room != ui.live.room || q->area != ui.live.area ||
        q->owner != ui.live.owner || !q->seat.session) return 0;
    for (int i = 0; i < ui.live.count; ++i) {
        const coop_arrow *a = &ui.live.arrows[i];
        if (a->id == q->id && a->seat.session == q->seat.session &&
            a->seat.joined_ns == q->seat.joined_ns) return 1;
    }
    return 0;
}

void coop_buddy_sync(coop_hud *h, int inventory) {
    pthread_mutex_lock(&lock);
    if (!same_page(h) || !inventory) ui.open = 0;
    if (!same_page(h)) ui.drawn_menu = 0;
    h->menu = ui.ready && inventory && h->room && !ui.queued.at ? 1 + ui.open : 0;
    if (h->menu != ui.drawn_menu) ui.drawn_menu = 0;
    h->disabled = ui.disabled;
    if (!ui.ready || ui.disabled || ui.queued.at || !h->full_map) h->choice = 0;
    ui.live = *h;
    if (!present(&ui.hover)) ui.hover = (coop_buddy_request){0};
    pthread_mutex_unlock(&lock);
}

void coop_buddy_drawn(const coop_hud *h) {
    pthread_mutex_lock(&lock);
    ui.drawn_menu = 0;
    ui.hover = (coop_buddy_request){0};
    if (same_page(h) && !ui.queued.at) {
        if (h->menu == ui.live.menu) ui.drawn_menu = h->menu;
        if (h->choice > 0 && h->choice <= h->count && !ui.disabled) {
            const coop_arrow *a = &h->arrows[h->choice-1];
            coop_buddy_request q = {h->room, h->owner, 0, h->area, a->id, a->seat};
            if (present(&q)) ui.hover = q;
        }
    }
    pthread_mutex_unlock(&lock);
}

uint64_t coop_buddy_buttons(uint64_t buttons, uint64_t now) {
    pthread_mutex_lock(&lock);
    ui.ready = 1;
    uint64_t edge = buttons & ~ui.prev;
    ui.prev = buttons;
    ui.hidden &= buttons;
    if (ui.cancellable && (edge & BACK)) {
        ui.hidden |= BACK;
        ui.queued = (coop_buddy_request){0};
        ui.cancellable = 0;
    } else if (ui.queued.at && ui.closing) {
        // 仅在等游戏解除暂停时吃掉再次确认。这里看到的是手按的 B，合成的 B 尚未加入。
        ui.hidden |= buttons & CONFIRM;
        if (edge & BACK) {
            ui.queued = (coop_buddy_request){0};
            ui.closing = 0;
        }
    } else if (ui.drawn_menu == 1 && (buttons & ROOM_KEYS) == ROOM_KEYS && (edge & ROOM_KEYS)) {
        ui.open = 1;
        ui.hidden |= ROOM_KEYS;
    } else if (ui.open) {
        ui.hidden |= buttons;
        if (edge & BACK) ui.open = ui.drawn_menu = 0;
        else if (ui.drawn_menu == 2 && (edge & TOGGLE)) ui.disabled = !ui.disabled;
        else if (ui.drawn_menu == 2 && (edge & CONFIRM) && !ui.disabled && !ui.live.disabled) {
            ui.queued = (coop_buddy_request){.room=ui.live.room, .owner=ui.live.owner,
                .area=ui.live.area, .id=-1, .at=now};
            ui.open = ui.drawn_menu = 0;
            ui.closing = now + 200000000ull;
        }
    } else if ((edge & CONFIRM) && !(buttons & BACK) && ui.hover.room && !ui.queued.at) {
        ui.queued = ui.hover;
        ui.queued.at = now;
        ui.hover = (coop_buddy_request){0};
        ui.hidden |= CONFIRM;
        ui.closing = now + 200000000ull;
    }
    buttons &= ~ui.hidden;
    if (now < ui.closing) buttons |= BACK;
    pthread_mutex_unlock(&lock);
    return buttons;
}

uint64_t s2a_mod_filter_buttons_v1(uint64_t buttons) {
    return coop_buddy_buttons(buttons, clock_gettime_nsec_np(CLOCK_MONOTONIC));
}

int coop_buddy_pending(coop_buddy_request *out, int paused) {
    pthread_mutex_lock(&lock);
    if (!paused) ui.closing = 0;
    *out = ui.queued;
    pthread_mutex_unlock(&lock);
    return out->at != 0;
}

void coop_buddy_allow_cancel(int enabled) {
    pthread_mutex_lock(&lock);
    ui.cancellable = enabled && ui.queued.at;
    pthread_mutex_unlock(&lock);
}

void coop_buddy_clear(void) {
    pthread_mutex_lock(&lock);
    ui.queued = ui.hover = (coop_buddy_request){0};
    ui.open = ui.drawn_menu = ui.cancellable = 0;
    ui.live = (coop_hud){0};
    ui.closing = 0;
    pthread_mutex_unlock(&lock);
}

void coop_buddy_reset(void) {
    pthread_mutex_lock(&lock);
    memset(&ui, 0, sizeof ui);
    pthread_mutex_unlock(&lock);
}
