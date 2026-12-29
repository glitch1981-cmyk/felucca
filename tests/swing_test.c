/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Host test of shared SWING (through hostsim.c):
 * 1. track + global SWG is capped at 100.
 * 2. the original Grids 8-pulse quarter-note phase holds swing for two pulses and sums
 *    to exactly one quarter; no native pattern/step sequencer is involved.
 * 3. the displayed SWG remains 0..100 and existing percent formats are unchanged. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int check(const char *what, int ok)
{
    printf("swing: %-75s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

static void set_swing(track_t *t, int own, int global)
{
    t->p[P_SSWING] = (int16_t)own;
    song.g[G_SWING] = (int16_t)global;
}

/* ------------------------------------------------------------ 1. sum --- */
static int test_sum(void)
{
    static const int C[][3] = {{0, 0, 0}, {30, 20, 50}, {60, 40, 100}, {100, 0, 100}, {0, 100, 100},
                               {70, 50, 100}, {100, 100, 100}};
    uint32_t k, bad = 0;
    host_tracks_init();
    for (k = 0; k < sizeof C / sizeof C[0]; k++) {
        set_swing(&trk[0], C[k][0], C[k][1]);
        bad += track_swing(&trk[0]) != C[k][2];
    }
    return check("track SWG + global SWG, at most 100 (0+0 30+20 60+40 100+0 0+100 70+50 100+100)", !bad);
}

/* ---------------------------------------------------- 2. Grids clock --- */
static int test_grids_swing(void)
{
    static const int C[][3] = {{100, 100, 100}, {100, 0, 100}, {0, 100, 100},
                               {30, 20, 50}, {0, 0, 0}};
    uint32_t c, k;
    int bad = 0;
    char what[160];
    const uint32_t quarter = 22050u;             /* 120 BPM at 44.1 kHz */
    for (c = 0; c < sizeof C / sizeof C[0]; c++) {
        uint32_t base = quarter / 8u, amount = base * (uint32_t)C[c][2] / 250u;
        uint32_t total = 0u, mismatch = 0u;
        for (k = 0; k < 8u; k++) {
            uint32_t want = (k & 2u) ? base - amount : base + amount;
            uint32_t got = mi_generator_step_length_for_swing(quarter, (uint32_t)C[c][2], (uint8_t)k);
            mismatch += got != want;
            total += got;
        }
        snprintf(what, sizeof what, "GRIDS 8 pulses: SWG %d + global %d -> %d, two-pulse phase, no swing drift",
                 C[c][0], C[c][1], C[c][2]);
        bad += check(what, !mismatch && total == (quarter / 8u) * 8u && quarter - total < 8u);
    }
    return bad;
}

/* -------------------------------------------------------- 4. display --- */
static const char *shown(const param_desc_t *d, int32_t v)
{
    static char val[12];
    const char *unit;
    param_format(d, v, val, &unit);
    return val;
}

static int test_display(void)
{
    int ok = 1;
    const param_desc_t *sw[3] = {&TP[P_SSWING], &GP[G_SWING], &TP[P_ASWING]};
    uint32_t k;
    for (k = 0; k < 3u; k++)
        ok &= sw[k]->fmt == F_PCT && sw[k]->min == 0 && sw[k]->max == 100 && !strcmp(shown(sw[k], 100), "100") &&
              !strcmp(shown(sw[k], 50), "50") && !strcmp(shown(sw[k], 0), "0");
    ok &= !strcmp(shown(&TP[P_SUS], 127), "100") && !strcmp(shown(&TP[P_SUS], 64), "50") &&
          !strcmp(shown(&TP[P_DLY], 0), "0");
    return check("display: SWG / global SWG / ARP SWG 100 -> 100 %, 50 -> 50 %; 0..127 percents unchanged", ok);
}

int main(void)
{
    int bad = test_sum() + test_grids_swing() + test_display();
    printf("swing: %s\n", bad ? "FAILED" : "all ok");
    return bad ? 1 : 0;
}
