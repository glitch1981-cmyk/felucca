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

    printf("grids: %s\n", bad ? "FAILED" : "all ok");
    return bad ? 1 : 0;
}
