#ifndef SUPREMACY_HUMANIZE_H
#define SUPREMACY_HUMANIZE_H

#include <stdint.h>

typedef struct {
    /* База (NDC/сек, сек) */
    float deadzone_ndc;
    float max_speed_ndc;
    float fov_deg_ref;        /* FOV, под который откалиброван max_speed_ndc (90) */
    float tau_x;              /* постоянная сглаживания по X (0.07) */
    float tau_y;              /* по Y, медленнее и точнее (0.11) */
    float inertia_tau;        /* инерция при потере/смене цели (0.18) */

    /* Реакция и "выстрелы" */
    float reaction_min_s;
    float reaction_max_s;
    float burst_pause_s;
    float burst_period_s;

    /* Промах-эпизод */
    float miss_prob;          /* вероятность эпизода на новую цель (0.18) */
    float miss_deg_max;       /* макс. угловой промах в эпизоде (1.4) */
    float miss_recover_s;     /* время возврата после промаха (0.22) */

    /* Джиттер */
    float jitter_amp_ndc;
    float jitter_hz;

    /* Дрейф параметров (медленное изменение "почерка") */
    float drift_amp;          /* доля от tau_x/tau_y (0.15) */
    float drift_period_s;     /* период дрейфа (27.0) */
} HumanizeCfg;

typedef struct {
    HumanizeCfg cfg;
    int      enabled;
    int      have_target;
    double   t_last;
    float    vx, vy;
    double   t_react_until;
    double   t_pause_until;
    double   t_next_burst;
    double   t_miss_until;
    float    miss_x, miss_y;  /* накопленный промах, NDC */
    float    drift_phase;
    float    ox, oy;
    uint32_t rng;
    uint32_t nseed;
} HumanizeState;

void hm_init(HumanizeState *st);
void hm_default_cfg(HumanizeCfg *cfg);
void hm_enable(HumanizeState *st, int on);
void hm_set_target(HumanizeState *st, int have_target);
int  hm_step(HumanizeState *st, float dx_ndc, float dy_ndc,
             float fov_deg, float dt_s, float *ox, float *oy);
void hm_reset(HumanizeState *st);

#endif
