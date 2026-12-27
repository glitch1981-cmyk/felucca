/* SPDX-License-Identifier: GPL-3.0-only
 * Original Mutable Instruments Grids core: deterministic host regression tests. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int check(const char *name, int ok)
{
    printf("grids: %-72s %s\n", name, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

static void settings_all_on(grids_settings_t *s)
{
    memset(s, 0, sizeof(*s));
    s->density[0] = s->density[1] = s->density[2] = 255u;
    s->mode = GRIDS_MODE_DRUMS;
}

/* DRUM is always polyphonic in the firmware. The generic host preset loader
 * derives VOICE from preset metadata, so enforce the engine invariant here. */
static void host_grids_drums(track_t *t)
{
    host_drums(t);
    t->p[P_VOICE] = V_POLY;
}

int main(void)
{
    grids_state_t g;
    grids_settings_t s;
    uint8_t out;
    int bad = 0;

    grids_init(&g);
    settings_all_on(&s);
    grids_set_settings(&g, &s);
    out = grids_tick(&g, 1u);
    bad += check("DRUMS node-map corner: BD + HH and HH accent match original node_10", out == 0x25u);
    bad += check("LFSR seed and three step-zero perturbation draws preserve original update order",
                 g.random_state == 0x1682u && g.part_perturbation[0] == 0u &&
                 g.part_perturbation[1] == 0u && g.part_perturbation[2] == 0u);
    grids_tick(&g, 1u);
    bad += check("second PPQN pulse has no repeated triggers", g.state == 0u && grids_step(&g) == 0u);
    grids_tick(&g, 1u);
    bad += check("third PPQN pulse advances the 3-pulse Grids step", grids_step(&g) == 1u);

    grids_init(&g);
    settings_all_on(&s);
    s.mode = GRIDS_MODE_EUCLIDEAN;
    s.options.euclidean_length[0] = s.options.euclidean_length[1] = s.options.euclidean_length[2] = 56u; /* length 8 */
    s.density[0] = s.density[1] = s.density[2] = 32u; /* LUT density 4 */
    grids_set_settings(&g, &s);
    out = grids_tick(&g, 1u);
    bad += check("Euclidean LUT row (8 steps / 4 density): three triggers and three reset bits",
                 out == 0x3fu);

    grids_init(&g);
    settings_all_on(&s);
    s.mode = GRIDS_MODE_EUCLIDEAN;
    s.options.euclidean_length[0] = s.options.euclidean_length[1] = s.options.euclidean_length[2] = 255u;
    s.density[0] = s.density[1] = s.density[2] = 255u;
    grids_set_settings(&g, &s);
    (void)grids_tick(&g, 1u); /* maximum legal LUT index: 1023 */
    bad += check("maximum Euclidean parameters remain within the 1024-entry LUT",
                 grids_step(&g) == 0u);


    /* The generator clock is independent of sequencer transport. Three MIDI
     * Clock pulses make one Grids step; native swing is applied once. */
    host_tracks_init();
    song.playing = 0u;
    host_grids_drums(&trk[0]);
    grids_param[8] = 0u;
    grids_param[7] = 1u;
    grids_params_changed(); /* clock tests exercise an enabled, autonomous Grids module */
    song.g[G_SWING] = 0;
    trk[0].p[P_SSWING] = 0;
    grids_settings.options.drums.x = 0u;
    grids_settings.options.drums.y = 0u;
    grids_settings.options.drums.randomness = 0u;
    grids_settings.density[0] = grids_settings.density[1] = grids_settings.density[2] = 255u;
    grids_settings.mode = GRIDS_MODE_DRUMS;
    grids_clock_reset();
    grids_clock_block(0u, 1u);
    bad += check("Grids starts while the sequencer is stopped",  grids_clock_started && grids_state.pulse == 1u &&
                 grids_step(&grids_state) == 0u && grids_phase_to_next == 1000u);
    grids_clock_block(1999u, 1u);
    bad += check("24-PPQN phase: two following pulses advance one Grids step at 3000 units",
                 grids_state.pulse == 2u && grids_step(&grids_state) == 0u && grids_phase_to_next == 1u);
    grids_clock_block(1u, 1u);
    bad += check("third pulse closes the step and advances Grids phase", grids_state.pulse == 0u &&
                 grids_step(&grids_state) == 1u && grids_phase_to_next == 1000u);

    song.g[G_SWING] = 50;
    grids_clock_reset();
    grids_clock_block(0u, 1u);
    bad += check("50% native swing lengthens the even Grids step by 20%", grids_phase_to_next == 1200u);
    grids_clock_block(2400u, 1u);
    bad += check("even swung step consumes 3600 phase units", grids_step(&grids_state) == 1u &&
                 grids_state.pulse == 0u && grids_phase_to_next == 1200u);
    grids_clock_block(3600u, 1u);
    bad += check("odd swung step shortens to 2400; paired steps retain 6000-unit phase",
                 grids_step(&grids_state) == 2u && grids_state.pulse == 1u && grids_phase_to_next == 1200u);

    song.g[G_SWING] = 0;
    song.g[G_BPM] = 120;
    grids_clock_reset();
    grids_clock_block(32u, 0u);
    bad += check("internal generator clock runs while the sequencer is stopped", 
                 grids_state.pulse == 1u && grids_step(&grids_state) == 0u &&
                 grids_phase_to_next == 1000u && grids_phase_remainder == 0u);
    grids_clock_reset();
    grids_clock_block(0u, 0u);
    {
        uint32_t q = beat_samples();
        grids_clock_block(q / 24u, 0u);
        bad += check("internal sample clock retains fractional 24-PPQN phase", grids_state.pulse == 1u &&
                     grids_phase_to_next == 1u);
        grids_clock_block(1u, 0u);
        bad += check("internal clock crosses the same 1000-unit pulse boundary", grids_state.pulse == 2u);
        song.g[G_BPM] = 60;
        grids_clock_block(0u, 0u);
        bad += check("internal tempo changes preserve the fractional Grids phase",
                     grids_phase_quarter == beat_samples() && grids_phase_remainder == 12000u);
    }

    bad += check("DRUMS accent bits produce velocity 127", grids_hit_velocity(0x08u, 0u) == 127u);
    grids_state.settings.mode = GRIDS_MODE_EUCLIDEAN;
    bad += check("Euclidean reset bits are not treated as accents", grids_hit_velocity(0x08u, 0u) == 96u);
    grids_state.settings.mode = GRIDS_MODE_DRUMS;

    /* External MIDI Clock has a generator-only phase that advances without
     * MIDI Start/Continue and is not reset by MIDI Stop. */
    song.playing = 0u;
    generator_clock_reset();
    generator_clock_pulse(1000u);
    bad += check("external generator clock arms without sequencer transport",
                 generator_clock.have_pulse && generator_clock_advance(1000u) == 0u);
    generator_clock_pulse(1020u);
    bad += check("external MIDI Clock advances generator phase while sequencer is stopped",
                 generator_clock_advance(1020u) == 1000u && !song.playing);
    generator_clock_pulse(1040u);
    bad += check("subsequent external clock pulses continue generator phase independently",
                 generator_clock_advance(1040u) == 1000u && !song.playing);

    /* Grids is assigned to the selected Felucca track; the other tracks remain ordinary. */
    host_tracks_init();
    host_grids_drums(&trk[0]);
    host_grids_drums(&trk[3]);
    song.playing = 0u;
    song.sel = 3u;
    grids_param[7] = 0; grids_params_changed();
    grids_param[8] = 3;
    grids_param[7] = 1; grids_params_changed();
    grids_settings.options.drums.x = 0u;
    grids_settings.options.drums.y = 0u;
    grids_settings.options.drums.randomness = 0u;
    grids_settings.density[0] = grids_settings.density[1] = grids_settings.density[2] = 255u;
    grids_settings.mode = GRIDS_MODE_DRUMS;
    grids_clock_reset();
    events_block(0u); /* production order: consume pending panic before the generator emits */
    {
        uint32_t i, t1 = 0u, t4 = 0u;
        for (i = 0; i < NVOICE; i++) {
            t1 += trk[0].v[i].active && trk[0].v[i].note == 36u;
            t4 += trk[3].v[i].active && trk[3].v[i].note == 36u;
        }
        if (!(!grids_track_active(&trk[0]) && grids_track_active(&trk[3]) && t1 == 0u && t4 == 1u)) {
            printf("grids: DIAG route target=4 enabled=%u active_t1=%u active_t4=%u engine_t4=%u eng_req_t4=%u kit_t4=%u bd_t1=%u bd_t4=%u\\n",
                   grids_param[7], grids_track_active(&trk[0]), grids_track_active(&trk[3]),
                   trk[3].engine, trk[3].eng_req, drum_kit_of(&trk[3]) != 0, t1, t4);
            for (i = 0; i < NVOICE; i++)
                if (trk[3].v[i].active)
                    printf("grids: DIAG route voice=%u active=%u gate=%u stage=%u note=%d vel=%d lane=%d\\n",
                           i, trk[3].v[i].active, trk[3].v[i].gate, trk[3].v[i].stage,
                           trk[3].v[i].note, trk[3].v[i].vel, trk[3].v[i].s[0]);
        }
        bad += check("Grids routes BD to the assigned Track 4 only",
                     !grids_track_active(&trk[0]) && grids_track_active(&trk[3]) && t1 == 0u && t4 == 1u);
    }
    {
        step_t step;
        memset(&step, 0, sizeof step);
        step.time = ST_NOTE;
        step.hit = 0xFFu;
        step.vel = 96u;
        seq_step(&trk[0], &step, 0u, div_samples(2u), SEQ_ROLLED);
        seq_step(&trk[3], &step, 0u, div_samples(2u), SEQ_ROLLED);
        bad += check("Grids ON excludes all STEP events on its assigned track only",
                     trk[0].seq_n == 8u && trk[3].seq_n == 0u);
    }
    /* Explicit OFF restores the complete STEP path on the assigned Track 4. */
    host_tracks_init();
    host_grids_drums(&trk[3]);
    song.sel = 3u;
    song.playing = 0u;
    grids_param[0] = 0; grids_param[1] = 0; grids_param[2] = 0;
    grids_param[3] = grids_param[4] = grids_param[5] = 255; grids_param[6] = 1;
    grids_param[7] = 0;
    grids_params_changed();
    grids_clock_reset();
    events_block(0u); /* OFF hand-back must release voices through the normal block path */
    {
        uint32_t i, held = 0u, active = 0u;
        for (i = 0; i < NVOICE; i++) {
            active += trk[3].v[i].active != 0u;
            held += trk[3].v[i].active && trk[3].v[i].gate;
        }
        if (grids_track_active(&trk[3]) || held) {
            printf("grids: DIAG OFF enabled=%u active_track=%u held_voices=%u active_voices=%u engine=%u eng_req=%u kit=%u seq_n=%u\\n",
                   grids_param[7], grids_track_active(&trk[3]), held, active, trk[3].engine,
                   trk[3].eng_req, drum_kit_of(&trk[3]) != 0, trk[3].seq_n);
            for (i = 0; i < NVOICE; i++)
                if (trk[3].v[i].active)
                    printf("grids: DIAG OFF voice=%u active=%u gate=%u stage=%u note=%d vel=%d lane=%d\\n",
                           i, trk[3].v[i].active, trk[3].v[i].gate, trk[3].v[i].stage,
                           trk[3].v[i].note, trk[3].v[i].vel, trk[3].v[i].s[0]);
        }
        /* One-shot drum tails may remain active after release; OFF must clear their gates. */
        bad += check("Grids OFF: generated percussion gates are released",
                     !grids_track_active(&trk[3]) && !held);
    }
    grids_param[7] = 1;
    grids_params_changed();
    grids_clock_reset();
    events_block(0u);
    {
        uint32_t i, kick = 0u, hat = 0u;
        for (i = 0; i < NVOICE; i++) if (trk[3].v[i].active) {
            kick += trk[3].v[i].note == 36u;
            hat += trk[3].v[i].note == 42u;
        }
        bad += check("Grids ON: BD and HH trigger the assigned Track 4 through its engine", grids_track_active(&trk[3]) && kick == 1u && hat == 1u);
    }

    /* Reset voices so the following checks count only their own trigger path. */
    host_tracks_init();
    host_grids_drums(&trk[0]);
    host_grids_drums(&trk[3]);
    song.sel = 3u;
    song.playing = 0u;
    /* OFF: all eight STEP lanes play. ON: the whole assigned track is owned. */
    {
        step_t step;
        memset(&step, 0, sizeof step);
        step.time = ST_NOTE;
        step.hit = 0xFFu;
        step.vel = 96u;
        grids_param[7] = 0;
        seq_step(&trk[3], &step, 0u, div_samples(2u), SEQ_ROLLED);
        bad += check("Grids OFF: assigned Track 4 STEP sequencer retains all eight drum lanes", trk[3].seq_n == 8u);
        grids_param[7] = 1;
        seq_step(&trk[3], &step, 1u, div_samples(2u), SEQ_ROLLED);
        bad += check("Grids ON: all assigned Track 4 STEP events are suppressed", trk[3].seq_n == 0u);
        seq_step(&trk[0], &step, 1u, div_samples(2u), SEQ_ROLLED);
        bad += check("Track 1 STEP events remain unchanged", trk[0].seq_n == 8u);
    }
    grids_param[7] = 1;
    host_grids_drums(&trk[3]);
    grids_settings.options.drums.x = 0u;
    grids_settings.options.drums.y = 0u;
    grids_settings.options.drums.randomness = 0u;
    grids_settings.density[0] = grids_settings.density[1] = grids_settings.density[2] = 255u;
    grids_settings.mode = GRIDS_MODE_DRUMS;
    grids_clock_reset();
    events_block(0u);
    {
        uint32_t i, kick = 0u, snare = 0u, hat = 0u, hat_vel = 0u;
        for (i = 0; i < NVOICE; i++)
            if (trk[3].v[i].active) {
                if (trk[3].v[i].note == 36u) kick++;
                if (trk[3].v[i].note == 38u) snare++;
                if (trk[3].v[i].note == 42u) { hat++; hat_vel = trk[3].v[i].vel; }
            }
        if (!(kick == 1u && snare == 0u && hat == 1u && hat_vel == 127u)) {
            printf("grids: DIAG step0 enabled=%u target=4 mode=%u state=0x%02x density=%u/%u/%u x=%u y=%u randomness=%u voices=%u/%u/%u hat_vel=%u\\n",
                   grids_param[7], grids_settings.mode, grids_state.state,
                   grids_settings.density[0], grids_settings.density[1], grids_settings.density[2],
                   grids_settings.options.drums.x, grids_settings.options.drums.y,
                   grids_settings.options.drums.randomness, kick, snare, hat, hat_vel);
            for (i = 0; i < NVOICE; i++)
                if (trk[3].v[i].active)
                    printf("grids: DIAG step0 voice=%u active=%u gate=%u stage=%u note=%d vel=%d lane=%d\\n",
                           i, trk[3].v[i].active, trk[3].v[i].gate, trk[3].v[i].stage,
                           trk[3].v[i].note, trk[3].v[i].vel, trk[3].v[i].s[0]);
        }
        bad += check("Grids step zero triggers BD and accented HH through the assigned engine",
                     kick == 1u && snare == 0u && hat == 1u && hat_vel == 127u);
    }
    {
        step_t step;
        uint32_t i, found = 0u;
        static const uint8_t expected[8] = {36u, 38u, 39u, 42u, 46u, 45u, 37u, 56u};
        memset(&step, 0, sizeof step);
        step.time = ST_NOTE;
        step.hit = 0xFFu;
        step.vel = 96u;
        seq_step(&trk[0], &step, 0u, div_samples(2u), SEQ_ROLLED);
        for (i = 0; i < trk[0].seq_n; i++)
            for (uint32_t j = 0; j < 8u; j++)
                if (trk[0].seq_notes[i] == expected[j]) found |= 1u << j;
        bad += check("unassigned Track 1 retains all eight ordinary DRUM lanes while Grids owns Track 4",
                     trk[0].seq_n == 8u && found == 0xFFu);
        memset(&step, 0, sizeof step);
        step.time = ST_NOTE;
        step.n = 3u;
        step.note[0] = 36u; step.note[1] = 38u; step.note[2] = 42u;
        step.vel = 96u;
        seq_step(&trk[3], &step, 1u, div_samples(2u), SEQ_ROLLED);
        bad += check("explicit GM Kick/Snare/Closed Hat notes cannot bypass Grids ownership",
                     trk[3].seq_n == 0u);
        song.playing = 0u;
        step.hit = 0xFFu;
        step.n = 0u;
        seq_step(&trk[0], &step, 2u, div_samples(2u), SEQ_ROLLED);
        bad += check("stopped STEP preview still exposes all eight lanes on an unassigned track",
                     trk[0].seq_n == 8u);
    }
    song.playing = 0u;
    grids_clock_reset();

    printf("grids: %s\n", bad ? "FAILED" : "all ok");
    return bad ? 1 : 0;
}
