// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_fx_state.h"

#include <math.h>
#include <string.h>

static int finite3(const float p[3]) { return isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]); }

void s2a_coop_fx_init(s2a_coop_fx_state *s) {
    if (!s) return;
    memset(s, 0, sizeof *s);
}

int s2a_coop_fx_beam_apply(s2a_coop_fx_state *s, const s2a_coop_fx_beam *b) {
    if (!s || !b || !b->area || b->what < 1 || b->what > 3 || b->kind >= 3 || b->target < -1 || b->target >= 8 ||
        !finite3(b->pos) || !finite3(b->aim) || !isfinite(b->speed)) return 0;
    for (int i = 0; i < s->beam_n; i++) {
        if (s->beam[i].hash == b->hash && s->beam[i].area == b->area) {
            s->beam[i] = *b;
            return 1;
        }
    }
    if (s->beam_n >= S2A_COOP_FX_BEAMS) {
        memmove(&s->beam[0], &s->beam[1], sizeof s->beam[0] * (S2A_COOP_FX_BEAMS - 1));
        s->beam_n--;
    }
    s->beam[s->beam_n++] = *b;
    return 1;
}

int s2a_coop_fx_drop_apply(s2a_coop_fx_state *s, const s2a_coop_fx_drop *d) {
    if (!s || !d || !(d->id & 0x80000000u) || !d->area || d->what < 1 || d->what > 2 || !isfinite(d->warn)) return 0;
    for (int i = 0; i < s->drop_n; i++) {
        if (s->drop[i].id == d->id) {
            s->drop[i] = *d;
            return 1;
        }
    }
    if (s->drop_n >= S2A_COOP_FX_DROPS) {
        memmove(&s->drop[0], &s->drop[1], sizeof s->drop[0] * (S2A_COOP_FX_DROPS - 1));
        s->drop_n--;
    }
    s->drop[s->drop_n++] = *d;
    return 1;
}

int s2a_coop_fx_lightning_apply(s2a_coop_fx_state *s, const s2a_coop_fx_lightning *l) {
    if (!s || !l || !l->area || !l->at_ns || !finite3(l->pos)) return 0;
    if (s->have_lightning && s->lightning.at_ns == l->at_ns) return 0;
    s->lightning = *l;
    s->have_lightning = 1;
    return 1;
}
