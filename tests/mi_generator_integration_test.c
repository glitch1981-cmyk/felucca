/* SPDX-License-Identifier: GPL-3.0-only */
/* End-to-end host test: original MI generator output -> Felucca track events.
 * Uses the real Marbles C++ implementation, not hostsim's inert test stub. */
#define FELUCCA_HOSTSIM_REAL_MARBLES 1
#define main hostsim_main
#include "hostsim.c"
#undef main

static uint32_t failures;

static void expect(const char *name, int ok)
{
    printf("MI generator integration: %-68s %s\n", name, ok ? "PASS" : "FAIL");
    failures += !ok;
}

static void reset_generator_runtime(void)
{
    mi_grids_release();
    mi_grids2_release();
    mi_marbles_release();
    mi_grids_initialized = mi_grids_enabled = mi_grids_gate_mask = 0u;
    mi_grids_settings_valid = 0u;
    memset(mi_grids_settings, 0, sizeof mi_grids_settings);
    mi_grids2_initialized = mi_grids2_enabled = mi_grids2_gate_mask = 0u;
    mi_grids2_settings_valid = 0u;
    memset(mi_grids2_settings, 0, sizeof mi_grids2_settings);
    memset(&mi_grids2, 0, sizeof mi_grids2);
    mi_marbles_initialized = mi_marbles_enabled = mi_marbles_reset_pending = 0u;
    memset(&mi_grids, 0, sizeof mi_grids);
    memset(mi_marbles_gate_active, 0, sizeof mi_marbles_gate_active);
    memset(mi_marbles_gate_release_pending, 0, sizeof mi_marbles_gate_release_pending);
    memset(mi_marbles_clock, 0, sizeof mi_marbles_clock);
    memset(mi_marbles_gate, 0, sizeof mi_marbles_gate);
    memset(mi_marbles_cv, 0, sizeof mi_marbles_cv);
    mi_marbles_note[0] = mi_marbles_note[1] = 60u;
    mi_generators_was_active = mi_generators_step_index = mi_generators_pulse_in_step = 0u;
    mi_marbles_clock_fall_pending = 0u;
    memset(&mi_grids_clock_grid, 0, sizeof mi_grids_clock_grid);
    memset(&midi_clock, 0, sizeof midi_clock);
    midi_clock.mode = 0u;
    memset(midi_arp_grid, 0, sizeof midi_arp_grid);
    memset(&midi_beat_grid, 0, sizeof midi_beat_grid);
    transport_req = aud_req = panic_req = 0u;
    mi_r = mi_w = 0u;
}

static void setup_tracks(void)
{
    uint32_t i;
    host_tracks_init();
    for (i = 0; i < NTRK; ++i) {
        host_preset(&trk[i], 0u, 0u);
        trk[i].p[P_VOICE] = V_MONO;
        mi_gen[i][0] = mi_gen[i][1] = mi_gen[i][2] = 64;
    mi_grids2_params[0] = 0; mi_grids2_params[1] = mi_grids2_params[2] = 64;
    mi_grids2_params[3] = 0; mi_grids2_params[4] = mi_grids2_params[5] = mi_grids2_params[6] = 64;
    }
    song.g[G_BPM] = 240;
    song.g[G_CLOCK] = 0;
    song.playing = 1u;
}

static int test_grids_track_routing(uint32_t lane, uint8_t expected_note)
{
    uint32_t i, blocks, before_seq;
    uint8_t saw = 0u, wrong = 0u;
    int32_t audio[2u * CTL], audio_peak = 0;
    step_t sentinel;
    reset_generator_runtime();
    setup_tracks();

    song.g[G_SYNC] = 1;
    song.g[G_NAME] = 0;
    song.g[G_DRLVL] = 64;
    song.g[G_DRREV] = 64;
    song.g[G_INFO] = 0;
    mi_gen[0][0] = lane == 0u ? 127 : 0;
    mi_gen[0][1] = lane == 1u ? 127 : 0;
    mi_gen[0][2] = lane == 2u ? 127 : 0;

    /* A sentinel STEP must remain untouched while GRIDS owns Track 1. */
    {
        const uint8_t sentinel_note = 126u;
        put_step(&trk[0], 0u, 1u, &sentinel_note, ST_NOTE, 0u);
        trk[0].p[P_SLEN] = 7;
        trk[0].seq_idx = 3u;
        sentinel = trk[0].step[0];
        before_seq = trk[0].seq_idx;
    }

    mi_grids_update_enable();
    mi_grids.random_state = 0x68BEu;
    blocks = (beat_samples() * 4u + CTL - 1u) / CTL; /* all 32 Grids steps */
    for (i = 0; i < blocks; ++i) {
        uint32_t j;
        mix_block(audio, CTL);                    /* full engine -> track -> mixer -> master audio path */
        for (j = 0; j < 2u * CTL; ++j) {
            int32_t a = audio[j] < 0 ? -audio[j] : audio[j];
            if (a > audio_peak) audio_peak = a;
        }
        if (trk[0].mono_note == expected_note)
            saw = 1u;
        if (trk[0].mono_note && trk[0].mono_note != expected_note)
            wrong = 1u;
    }

    expect(lane == 0u ? "GRIDS BD events reach Track 1 as MIDI 36" :
           lane == 1u ? "GRIDS SD events reach Track 1 as MIDI 38" :
                        "GRIDS HH events reach Track 1 as MIDI 42",
           saw && !wrong);
    expect("GRIDS-triggered Track 1 events produce non-silent audio through the master mix", audio_peak > 0);
    expect("GRIDS does not run or rewrite Track 1 STEP", trk[0].seq_idx == before_seq &&
           !memcmp(&trk[0].step[0], &sentinel, sizeof sentinel));
    expect("GRIDS sends no events to Tracks 2, 3 or 4",
           trk[1].mono_note == 0u && trk[2].mono_note == 0u && trk[3].mono_note == 0u);
    return saw && !wrong && trk[0].seq_idx == before_seq &&
           !memcmp(&trk[0].step[0], &sentinel, sizeof sentinel) &&
           trk[1].mono_note == 0u && trk[2].mono_note == 0u && trk[3].mono_note == 0u;
}

static int test_grids2_track_routing(uint32_t lane, uint8_t expected_note)
{
    uint32_t i, blocks;
    uint8_t saw = 0u, wrong = 0u;
    int32_t audio[2u * CTL], audio_peak = 0;
    reset_generator_runtime();
    setup_tracks();
    song.g[G_SYNC] = 0;
    mi_grids2_params[0] = 1;
    mi_grids2_params[1] = 64;
    mi_grids2_params[2] = 64;
    mi_grids2_params[3] = 0;
    mi_grids2_params[4] = lane == 0u ? 127 : 0;
    mi_grids2_params[5] = lane == 1u ? 127 : 0;
    mi_grids2_params[6] = lane == 2u ? 127 : 0;
    mi_grids2_update_enable();
    mi_grids2.random_state = 0x68BEu;
    blocks = (beat_samples() * 4u + CTL - 1u) / CTL;
    for (i = 0; i < blocks; ++i) {
        uint32_t j;
        mix_block(audio, CTL);
        for (j = 0; j < 2u * CTL; ++j) {
            int32_t a = audio[j] < 0 ? -audio[j] : audio[j];
            if (a > audio_peak) audio_peak = a;
        }
        if (trk[0].mono_note == expected_note) saw = 1u;
        if (trk[0].mono_note && trk[0].mono_note != expected_note) wrong = 1u;
    }
    expect(lane == 0u ? "GRIDS 2 TOM routes MIDI 45" :
           lane == 1u ? "GRIDS 2 CLAP routes MIDI 39" : "GRIDS 2 RIM routes MIDI 37",
           saw && !wrong);
    expect("GRIDS 2 produces audio while GRIDS 1 is disabled", audio_peak > 0);
    expect("GRIDS 2 sends no notes to Tracks 2-4",
           trk[1].mono_note == 0u && trk[2].mono_note == 0u && trk[3].mono_note == 0u);
    return saw && !wrong && trk[1].mono_note == 0u &&
           trk[2].mono_note == 0u && trk[3].mono_note == 0u;
}

static int test_grids2_algorithm_matches_grids1(void)
{
    static const uint8_t cases[][6] = {
        {  0u,   0u,   0u,   0u,   0u,   0u},
        { 32u,  48u,  16u,  24u,  64u,  96u},
        { 64u,  64u,  64u, 127u,   0u, 127u},
        { 96u,  32u,  80u, 127u, 127u, 127u},
        {127u, 127u, 127u,   0u, 127u,   0u}
    };
    uint32_t c, pulse;
    int ok = 1;

    for (c = 0; c < sizeof cases / sizeof cases[0]; ++c) {
        uint16_t seed = (uint16_t)(0x1357u + c * 0x1111u);
        mi_grids_init(&mi_grids, seed);
        mi_grids_init(&mi_grids2, seed);
        mi_grids_reset(&mi_grids);
        mi_grids_reset(&mi_grids2);
        mi_grids_set_options(&mi_grids, 0u, 0u, 0u);
        mi_grids_set_options(&mi_grids2, 0u, 0u, 0u);
        mi_grids_set_drum_settings(&mi_grids, cases[c][0], cases[c][1],
                                   cases[c][2], &cases[c][3]);
        mi_grids_set_drum_settings(&mi_grids2, cases[c][0], cases[c][1],
                                   cases[c][2], &cases[c][3]);
        for (pulse = 0; pulse < 96u; ++pulse) {
            mi_grids_tick_clock(&mi_grids, 1u);
            mi_grids_tick_clock(&mi_grids2, 1u);
            if (mi_grids_state(&mi_grids) != mi_grids_state(&mi_grids2))
                ok = 0;
        }
    }
    expect("GRIDS 2 matches GRIDS 1's original MI algorithm for equal X/Y/RAND and density", ok);
    return ok;
}

static int test_grids2_page_bindings(void)
{
    uint32_t i, page = NPAGES, dens = NPAGES;
    int16_t *value = 0;
    int ok = 1;
    for (i = 0; i < NPAGES; ++i) {
        if (PAGES[i].fam == FAM_SEQ && PAGES[i].id[0] == P_GRIDS2_ON) page = i;
        if (PAGES[i].fam == FAM_SEQ && PAGES[i].id[0] == P_GRIDS2_TOM) dens = i;
    }
    ok &= page < NPAGES && dens < NPAGES;
    if (page < NPAGES) {
        const uint8_t ids[4] = {P_GRIDS2_ON, P_GRIDS2_X, P_GRIDS2_Y, P_GRIDS2_RAND};
        for (i = 0; i < 4u; ++i) {
            const param_desc_t *desc = page_desc(&PAGES[page], i, &value);
            ok &= PAGES[page].id[i] == ids[i] && desc == &grids2_desc[i] &&
                  value == &mi_grids2_params[i];
        }
    }
    if (dens < NPAGES) {
        const uint8_t ids[3] = {P_GRIDS2_TOM, P_GRIDS2_CLAP, P_GRIDS2_RIM};
        for (i = 0; i < 3u; ++i) {
            const param_desc_t *desc = page_desc(&PAGES[dens], i, &value);
            ok &= PAGES[dens].id[i] == ids[i] && desc == &grids2_desc[i + 4u] &&
                  value == &mi_grids2_params[i + 4u];
        }
    }
    expect("GRIDS 2 pages bind ON/X/Y/RAND and three independent densities", ok);
    return ok;
}

static int test_marbles_tracks_and_manual_track4(void)
{
    static const uint8_t track4_note = 60u;
    static const uint8_t t_step_note = 126u;
    static const uint8_t x_step_note = 127u;
    uint32_t i, blocks, t2_seq, t3_seq, t4_seq, sound2, sound3;
    uint8_t saw_t1 = 0u, saw_t2 = 0u, saw_t4 = 0u;
    uint8_t wrong_t1 = 0u, wrong_t2 = 0u;
    int32_t audio[2u * CTL], audio_peak = 0;
    int ok;

    reset_generator_runtime();
    setup_tracks();
    song.g[G_NAME] = 1;
    song.g[G_SYNC] = 0;
    song.g[G_MIDI] = 2; /* original bipolar +/-5 V Y range */

    /* T1/X1 -> Track 2, T2/X3 -> Track 3. Sentinel STEP notes must not play. */
    trk[1].p[P_M_TMODEL] = 0;   /* original complementary Bernoulli */
    trk[1].p[P_M_TRANGE] = 1;
    trk[1].p[P_M_TDEJA] = 0;
    trk[1].p[P_M_TLEN] = 74;    /* all 75 original LENGTH detents; index 74 = 16 */
    trk[1].p[P_M_TPW] = 127;
    trk[1].p[P_M_TPWS] = 0;
    trk[1].p[P_M_DV] = 0;
    mi_gen[1][0] = 64; /* T rate */
    mi_gen[1][1] = 64; /* T bias: both complementary outputs occur */
    mi_gen[1][2] = 0;  /* T jitter */

    trk[2].p[P_M_XMODE] = 0;
    trk[2].p[P_M_XRANGE] = 2;
    trk[2].p[P_M_XSCALE] = 0;
    trk[2].p[P_M_YSPREAD] = 64;
    trk[2].p[P_M_YBIAS] = 64;
    trk[2].p[P_M_YSTEPS] = 0;
    trk[2].p[P_ED_FX] = 6;
    mi_gen[2][0] = mi_gen[2][1] = mi_gen[2][2] = 64;

    trk[1].p[P_SLEN] = 7;
    trk[2].p[P_SLEN] = 7;
    trk[3].p[P_SLEN] = 7;
    put_step(&trk[1], 0u, 1u, &t_step_note, ST_NOTE, 0u);
    put_step(&trk[2], 0u, 1u, &x_step_note, ST_NOTE, 0u);
    for (i = 0; i < 7u; ++i)
        put_step(&trk[3], i, 1u, &track4_note, ST_NOTE, 0u);
    trk[1].seq_idx = 2u;
    trk[2].seq_idx = 3u;
    trk[3].seq_idx = 0u;
    t2_seq = trk[1].seq_idx;
    t3_seq = trk[2].seq_idx;
    t4_seq = trk[3].seq_idx;
    sound2 = (uint32_t)trk[1].p[P_E0];
    sound3 = (uint32_t)trk[2].p[P_E0];

    mi_marbles_init(0x13579BDFu, 44100u);
    mi_marbles_initialized = 1u;
    mi_marbles_update_enable();

    /* Sixteen quarter notes give the original T ramp extractor time to lock
     * and let both complementary T outputs trigger their assigned tracks. */
    blocks = (beat_samples() * 16u + CTL - 1u) / CTL;
    for (i = 0; i < blocks; ++i) {
        uint32_t j;
        mix_block(audio, CTL);
        for (j = 0; j < 2u * CTL; ++j) {
            int32_t a = audio[j] < 0 ? -audio[j] : audio[j];
            if (a > audio_peak) audio_peak = a;
        }
        if (trk[1].mono_note && trk[1].mono_note != t_step_note)
            saw_t1 = 1u;
        if (trk[2].mono_note && trk[2].mono_note != x_step_note)
            saw_t2 = 1u;
        if (trk[1].mono_note == t_step_note)
            wrong_t1 = 1u;
        if (trk[2].mono_note == x_step_note)
            wrong_t2 = 1u;
        if (trk[3].mono_note == track4_note)
            saw_t4 = 1u;
    }

    expect("real Marbles T1/X1 output generates notes on Track 2", saw_t1 && !wrong_t1);
    expect("real Marbles T2/X3 output generates notes on Track 3", saw_t2 && !wrong_t2);
    expect("Marbles-triggered notes produce non-silent audio through the master mix", audio_peak > 0);
    expect("Marbles owns Tracks 2/3 but their legacy STEP data and cursors stay isolated",
           trk[1].seq_idx == t2_seq && trk[2].seq_idx == t3_seq &&
           trk[1].step[0].note[0] == t_step_note && trk[2].step[0].note[0] == x_step_note);
    expect("Track 4 pattern data stays dormant in live mode",
           !saw_t4 && trk[3].seq_idx == t4_seq);
    expect("Marbles leaves Track 1 and all manually editable sound parameters alone",
           trk[0].mono_note == 0u && (uint32_t)trk[1].p[P_E0] == sound2 &&
           (uint32_t)trk[2].p[P_E0] == sound3);

    song.g[G_NAME] = 0;
    mi_marbles_update_enable();
    ok = !mi_marbles_enabled && !mi_marbles_gate_active[0] &&
         !mi_marbles_gate_active[1] && !mi_marbles_gate_release_pending[0] &&
         !mi_marbles_gate_release_pending[1] && trk[1].mono_note == 0u &&
         trk[2].mono_note == 0u;
    expect("disabling Marbles releases both generated track notes", ok);
    return saw_t1 && saw_t2 && !saw_t4 && !wrong_t1 && !wrong_t2 &&
           trk[1].seq_idx == t2_seq && trk[2].seq_idx == t3_seq &&
           trk[3].seq_idx == t4_seq && ok;
}

static int test_marbles_quick_page_bindings(void)
{
    uint32_t i, page = NPAGES;
    int16_t *value = 0;
    int ok = 1;

    for (i = 0; i < NPAGES; ++i)
        if (PAGES[i].fam == FAM_ARP && PAGES[i].id[0] == G_NAME) {
            page = i;
            break;
        }
    ok &= page < NPAGES;
    if (page < NPAGES) {
        ok &= PAGES[page].id[1] == P_GRIDS_BD &&
              PAGES[page].id[2] == P_GRIDS_SD &&
              PAGES[page].id[3] == P_GRIDS_HH;
        for (i = 0; i < 4u; ++i) {
            const param_desc_t *desc = page_desc(&PAGES[page], i, &value);
            if (i == 0u)
                ok &= desc == &GP[G_NAME] && value == &song.g[G_NAME];
            else
                ok &= (desc == &marbles_t_desc[i - 1u] ||
                       (i == 1u && desc == &marbles_t_rate_limited_desc)) &&
                      value == &mi_gen[1][i - 1u];
        }
    }
    if (!ok && page < NPAGES) {
        printf("MARBLES PAGE DEBUG: page=%u ids=%u/%u/%u/%u expected=%u/%u/%u\n",
               (unsigned)page, PAGES[page].id[0], PAGES[page].id[1], PAGES[page].id[2], PAGES[page].id[3],
               P_GRIDS_BD, P_GRIDS_SD, P_GRIDS_HH);
        for (uint32_t k = 0; k < 4u; ++k) {
            const param_desc_t *d = page_desc(&PAGES[page], k, &value);
            printf("  slot %u desc=%p value=%p expected_value=%p normal=%p limited=%p global=%p\n",
                   (unsigned)k, (void *)d, (void *)value,
                   (void *)(k ? &mi_gen[1][k - 1u] : &song.g[G_NAME]),
                   (void *)(k ? &marbles_t_desc[k - 1u] : &GP[G_NAME]),
                   (void *)&marbles_t_rate_limited_desc, (void *)&GP[G_NAME]);
        }
    }
    expect("MARBLES first page maps K1 ON/OFF and K2-K4 to original T RATE/BIAS/JITTER", ok);
    return ok;
}

static int test_manual_track4_keeps_arp_and_avoids_immediate_recording(void)
{
    track_t *t;
    step_t before;
    uint32_t seq_idx;
    int held, untouched, released;

    reset_generator_runtime();
    setup_tracks();
    t = &trk[3];
    memset(midi_notes, 0, sizeof midi_notes);
    memset(mchord, 0, sizeof mchord);
    memset(midi_owners, 0, sizeof midi_owners);
    memset(midi_ch, 0, sizeof midi_ch);
    t->p[P_AMODE] = 1;                 /* Track 4's native ARP remains available */
    song.rec = (uint8_t)(1u << 3);     /* recording may occur on an ARP step, not on key-down */
    step_record_mask = 0u;
    before = t->step[0];
    seq_idx = t->seq_idx;

    input_on(t, 60u, 100u);
    held = t->nheld == 1u && t->held[0] == 60u && t->arp_phys == 1u &&
           t->arp_pos == 0xFFFFFFFu;
    untouched = !memcmp(&before, &t->step[0], sizeof before) && t->seq_idx == seq_idx;
    input_off(t, 60u);
    released = t->nheld == 0u && t->arp_phys == 0u;

    expect("Track 4 manual key input still feeds its native ARP", held);
    expect("manual key-down does not write pattern data or advance a sequence", untouched);
    expect("manual note-off releases the held ARP key", released);
    song.rec = 0u;
    return held && untouched && released;
}

static int test_live_transport_preserves_sound_state(void)
{
    int16_t sound_params[NTRK][P_COUNT];
    step_t sound_steps[NTRK][NSTEP];
    uint8_t engine_req[NTRK], engine[NTRK], preset[NTRK];
    uint32_t i;
    int ok;

    reset_generator_runtime();
    setup_tracks();
    memset(motion_active, 0, sizeof motion_active);
    memset(motion_locked, 0, sizeof motion_locked);
    motion_base_valid = 0u;
    for (i = 0; i < NTRK; ++i) {
        memcpy(sound_params[i], trk[i].p, sizeof sound_params[i]);
        memcpy(sound_steps[i], trk[i].step, sizeof sound_steps[i]);
        engine_req[i] = trk[i].eng_req;
        engine[i] = trk[i].engine;
        preset[i] = trk[i].preset;
    }

    song.playing = 0u;
    song.tick = 123u;
    beat_pos = 321u;
    beat_n = 2u;
    clk_pos = 456u;
    live_transport_prepare();
    live_transport_start();

    ok = song.playing && song.tick == 0u && beat_pos == 0u &&
         beat_n == 0u && clk_pos == CLK_START;
    for (i = 0; i < NTRK; ++i)
        ok &= !memcmp(sound_params[i], trk[i].p, sizeof sound_params[i]) &&
              !memcmp(sound_steps[i], trk[i].step, sizeof sound_steps[i]) &&
              engine_req[i] == trk[i].eng_req && engine[i] == trk[i].engine &&
              preset[i] == trk[i].preset;
    expect("live transport Start resets shared timing without changing sounds or step data", ok);

    clk_pos = 777u;
    song.tick = 88u;
    song.playing = 0u;
    live_transport_continue();
    ok = song.playing && clk_pos == 777u && song.tick == 88u;
    expect("live transport Continue resumes without rewinding phase", ok);

    live_transport_stop();
    ok = !song.playing;
    for (i = 0; i < NTRK; ++i)
        ok &= !memcmp(sound_params[i], trk[i].p, sizeof sound_params[i]) &&
              !memcmp(sound_steps[i], trk[i].step, sizeof sound_steps[i]) &&
              engine_req[i] == trk[i].eng_req && engine[i] == trk[i].engine &&
              preset[i] == trk[i].preset;
    expect("live transport Stop releases generator state without altering instruments", ok);
    return ok;
}

int main(void)
{
    int ok = 1;
    setvbuf(stdout, NULL, _IONBF, 0);
    ok &= test_grids_track_routing(0u, 36u);
    ok &= test_grids_track_routing(1u, 38u);
    ok &= test_grids_track_routing(2u, 42u);
    ok &= test_grids2_track_routing(0u, 45u);
    ok &= test_grids2_track_routing(1u, 39u);
    ok &= test_grids2_track_routing(2u, 37u);
    ok &= test_grids2_algorithm_matches_grids1();
    ok &= test_grids2_page_bindings();
    ok &= test_marbles_tracks_and_manual_track4();
    ok &= test_marbles_quick_page_bindings();
    ok &= test_manual_track4_keeps_arp_and_avoids_immediate_recording();
    ok &= test_live_transport_preserves_sound_state();
    puts(ok ? "MI GENERATOR INTEGRATION PASSED" : "MI GENERATOR INTEGRATION FAILED");
    return ok ? 0 : 1;
}
