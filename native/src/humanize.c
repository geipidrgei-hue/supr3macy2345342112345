#include "humanize.h"

#include <math.h>
#include <string.h>

static uint32_t xs32(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x ? x : 0x9E3779B9u;
    return *s;
}

static float frand01(uint32_t *s) {
    return (float)(xs32(s) >> 8) * (1.0f / 16777216.0f);
}

static float frand_range(uint32_t *s, float lo, float hi) {
    return lo + (hi - lo) * frand01(s);
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float smooth_a(float tau, float dt) {
    if (tau <= 1e-5f) return 1.0f;
    float x = dt / tau;
    if (x > 6.0f) return 1.0f;
    return 1.0f - expf(-x);
}

static float fractal_noise(float t, uint32_t seed) {
    float p0 = (float)(seed & 0xFFFF) * (1.0f / 65536.0f) * 6.2831853f;
    float p1 = (float)((seed >> 8) & 0xFFFF) * (1.0f / 65536.0f) * 6.2831853f;
    float p2 = (float)((seed >> 16) & 0xFFFF) * (1.0f / 65536.0f) * 6.2831853f;
    float n = sinf(t * 1.0f + p0)
            + 0.55f * sinf(t * 2.31f + p1)
            + 0.27f * sinf(t * 5.17f + p2);
    return n * (1.0f / 1.82f);
}

static void clamp_vec(float *x, float *y, float max_len) {
    float m2 = (*x) * (*x) + (*y) * (*y);
    if (m2 > max_len * max_len && m2 > 1e-12f) {
        float s = max_len / sqrtf(m2);
        *x *= s;
        *y *= s;
    }
}

void hm_default_cfg(HumanizeCfg *cfg) {
    if (!cfg) return;
    cfg->deadzone_ndc   = 0.0035f;
    cfg->max_speed_ndc  = 2.2f;
    cfg->fov_deg_ref    = 90.0f;
    cfg->tau_x          = 0.070f;
    cfg->tau_y          = 0.110f;
    cfg->inertia_tau    = 0.180f;
    cfg->reaction_min_s = 0.065f;
    cfg->reaction_max_s = 0.150f;
    cfg->burst_pause_s  = 0.110f;
    cfg->burst_period_s = 0.55f;
    cfg->miss_prob      = 0.18f;
    cfg->miss_deg_max   = 1.40f;
    cfg->miss_recover_s = 0.220f;
    cfg->jitter_amp_ndc = 0.0005f;
    cfg->jitter_hz      = 10.0f;
    cfg->drift_amp      = 0.15f;
    cfg->drift_period_s = 27.0f;
}

void hm_init(HumanizeState *st) {
    if (!st) return;
    memset(st, 0, sizeof *st);
    hm_default_cfg(&st->cfg);
    st->rng = 0xC0FFEE11u;
    st->nseed = 0x1234567u;
}

void hm_reset(HumanizeState *st) {
    if (!st) return;
    st->vx = st->vy = 0.0f;
    st->ox = st->oy = 0.0f;
    st->t_react_until = 0.0;
    st->t_pause_until = 0.0;
    st->t_miss_until = 0.0;
    st->miss_x = st->miss_y = 0.0f;
    st->have_target = 0;
}

void hm_enable(HumanizeState *st, int on) {
    if (!st) return;
    st->enabled = on ? 1 : 0;
    if (!st->enabled) hm_reset(st);
}

void hm_set_target(HumanizeState *st, int have_target) {
    if (!st) return;
    if (!have_target && st->have_target) {
        st->t_react_until = 0.0;
    }
    st->have_target = have_target ? 1 : 0;
}

int hm_step(HumanizeState *st, float dx_ndc, float dy_ndc,
            float fov_deg, float dt_s, float *ox, float *oy) {
    if (!st || !ox || !oy) return 0;
    *ox = *oy = 0.0f;

    if (!st->enabled) return 0;

    if (!(dt_s > 0.0f)) dt_s = 0.016f;
    if (dt_s > 0.05f)  dt_s = 0.05f;

    const double now = st->t_last + (double)dt_s;
    st->t_last = now;

    if (!st->have_target) {
        float a = smooth_a(st->cfg.inertia_tau, dt_s);
        st->vx *= (1.0f - a);
        st->vy *= (1.0f - a);
        st->ox = st->vx * dt_s;
        st->oy = st->vy * dt_s;
        if (fabsf(st->ox) < 1e-6f && fabsf(st->oy) < 1e-6f) return 0;
        *ox = st->ox; *oy = st->oy;
        return 1;
    }

    float adx = fabsf(dx_ndc), ady = fabsf(dy_ndc);
    if (adx < st->cfg.deadzone_ndc && ady < st->cfg.deadzone_ndc) {
        float a = smooth_a(st->cfg.tau_x, dt_s);
        st->vx *= (1.0f - a);
        st->vy *= (1.0f - a);
        return 0;
    }

    float fov = (fov_deg > 5.0f && fov_deg < 170.0f) ? fov_deg : st->cfg.fov_deg_ref;
    float fov_scale = st->cfg.fov_deg_ref / fov;
    if (fov_scale < 0.5f) fov_scale = 0.5f;
    if (fov_scale > 2.0f) fov_scale = 2.0f;

    float drift = sinf((float)now * (6.2831853f / st->cfg.drift_period_s))
                * st->cfg.drift_amp;
    float tau_x = st->cfg.tau_x * (1.0f + drift);
    float tau_y = st->cfg.tau_y * (1.0f - drift * 0.7f);
    if (tau_x < 0.02f) tau_x = 0.02f;
    if (tau_y < 0.03f) tau_y = 0.03f;

    if (st->t_react_until == 0.0) {
        float r = frand_range(&st->rng, st->cfg.reaction_min_s, st->cfg.reaction_max_s);
        st->t_react_until = now + (double)r;
        st->t_next_burst  = now + (double)st->cfg.burst_period_s
                          * (0.6f + 0.8f * frand01(&st->rng));
        if (frand01(&st->rng) < st->cfg.miss_prob) {
            float ang = frand01(&st->rng) * 6.2831853f;
            float mag = frand_range(&st->rng, 0.35f, 1.0f) * st->cfg.miss_deg_max;
            float rad = mag * 0.0174533f;
            st->miss_x = cosf(ang) * rad * 0.5f;
            st->miss_y = sinf(ang) * rad * 0.5f;
            st->t_miss_until = now + (double)st->cfg.miss_recover_s;
        } else {
            st->miss_x = st->miss_y = 0.0f;
            st->t_miss_until = 0.0;
        }
    }
    if (now < st->t_react_until) return 0;

    if (now < st->t_pause_until) return 0;
    if (now >= st->t_next_burst) {
        float p = frand_range(&st->rng, st->cfg.burst_pause_s * 0.6f,
                              st->cfg.burst_pause_s * 1.4f);
        st->t_pause_until = now + (double)p;
        st->t_next_burst  = now + (double)st->cfg.burst_period_s
                          * (0.6f + 0.8f * frand01(&st->rng));
        return 0;
    }

    float miss_w = 0.0f;
    if (st->t_miss_until > 0.0) {
        double rem = st->t_miss_until - now;
        if (rem <= 0.0) {
            st->miss_x = st->miss_y = 0.0f;
            st->t_miss_until = 0.0;
        } else {
            float t = (float)(rem / (double)st->cfg.miss_recover_s);
            miss_w = t * t * (3.0f - 2.0f * t);
        }
    }
    float ex = dx_ndc + st->miss_x * miss_w;
    float ey = dy_ndc + st->miss_y * miss_w;

    float mag = sqrtf(ex * ex + ey * ey);
    float des_vx, des_vy;
    if (mag > 1e-6f) {
        float spd = clampf(mag / 0.09f, 0.0f, st->cfg.max_speed_ndc) * fov_scale;
        des_vx = (ex / mag) * spd;
        des_vy = (ey / mag) * spd;
    } else {
        des_vx = des_vy = 0.0f;
    }

    float ax = smooth_a(tau_x, dt_s);
    float ay = smooth_a(tau_y, dt_s);
    st->vx += (des_vx - st->vx) * ax;
    st->vy += (des_vy - st->vy) * ay;

    float jt = (float)now * st->cfg.jitter_hz;
    float jx = fractal_noise(jt, st->nseed) * st->cfg.jitter_amp_ndc;
    float jy = fractal_noise(jt * 1.13f + 3.7f, st->nseed ^ 0xA5A5A5A5u)
             * st->cfg.jitter_amp_ndc * 0.85f;

    float sx = st->vx * dt_s + jx;
    float sy = st->vy * dt_s + jy;

    if (fabsf(sx) > adx) sx = (dx_ndc >= 0.f) ? adx : -adx;
    if (fabsf(sy) > ady) sy = (dy_ndc >= 0.f) ? ady : -ady;

    clamp_vec(&sx, &sy, st->cfg.max_speed_ndc * dt_s * 1.6f);

    st->ox = sx;
    st->oy = sy;
    *ox = sx;
    *oy = sy;
    return (sx != 0.0f || sy != 0.0f);
}
