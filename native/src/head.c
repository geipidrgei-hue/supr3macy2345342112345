#include "head.h"
#include "game.h"
#include "mem.h"
#include "offsets.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static AimState g_state;
static int g_bone_key = BONE_KEY_HEAD;
static float g_fov_ndc = 0.25f;
static float g_max_dist_m = AIM_MAX_DIST_M;
static int g_enemy_only = 1;

void aim_set_params(int bone_key, float fov_ndc, float max_dist_m, int enemy_only) {
    g_bone_key = (bone_key >= 0) ? bone_key : BONE_KEY_HEAD;
    g_fov_ndc = (fov_ndc > 0.01f && fov_ndc < 2.5f) ? fov_ndc : 0.25f;
    g_max_dist_m = (max_dist_m > 1.0f && max_dist_m <= 300.0f) ? max_dist_m : AIM_MAX_DIST_M;
    g_enemy_only = enemy_only ? 1 : 0;
}

void aim_init(void) {
    memset(&g_state, 0, sizeof g_state);
    g_state.target.bone_key = -1;
    g_state.target.owner_id = -1;
}

void aim_enable(int on) {
    g_state.enabled = on ? 1 : 0;
    if (!g_state.enabled) {
        g_state.have_target = 0;
        g_state.target.bone_key = -1;
        g_state.target.owner_id = -1;
    }
}

int aim_is_enabled(void) {
    return g_state.enabled;
}

static int find_head_bone(const Bone2D *bones, int nbones, Bone2D *out) {
    const int fallback_keys[] = { g_bone_key, 10, 9, 8 };
    for (int f = 0; f < 4; f++) {
        int want = fallback_keys[f];
        if (want < 0) continue;
        for (int i = 0; i < nbones; i++) {
            if (bones[i].key == want) {
                *out = bones[i];
                return 1;
            }
        }
    }
    return 0;
}

int aim_select(const void *boxes_v, int nboxes,
               const float *vp,
               const float local_pos[3],
               const char *local_team_valid,
               const uint8_t *teams,
               const int *hps,
               const int *owner_ids,
               AimState *out,
               const char **out_reason) {
    (void)vp;
    (void)local_pos;
    (void)local_team_valid;

    out->have_target = 0;
    out->target.bone_key = -1;
    out->target.owner_id = -1;

    if (!out->enabled) {
        if (out_reason) *out_reason = "disabled";
        return 0;
    }
    if (BONE_KEY_HEAD < 0) {
        if (out_reason) *out_reason = "head_bone_unconfirmed";
        return 0;
    }
    if (!boxes_v || nboxes <= 0) {
        if (out_reason) *out_reason = "no_boxes";
        return 0;
    }

    const EspBoxOut *boxes = (const EspBoxOut *)boxes_v;
    int limit = nboxes < AIM_MAX_TARGETS ? nboxes : AIM_MAX_TARGETS;

    int   best_idx = -1;
    float best_score = 1e9f;
    Bone2D best_bone = {0};
    float best_dx = 0.f, best_dy = 0.f;

    for (int i = 0; i < limit; i++) {
        const EspBoxOut *b = &boxes[i];
        if (g_enemy_only && b->rel == 1) continue; /* friendly */
        if (b->rel == 2) continue;                 /* неизвестная команда — не трогаем */
        if (b->hp == 0) continue;                  /* мёртв/невалиден */
        if (b->dist > g_max_dist_m) continue;

        Bone2D head;
        if (!find_head_bone(b->bones, b->nbones, &head)) continue;

        float dx = head.nx;
        float dy = head.ny;
        float fov_d = sqrtf(dx * dx + dy * dy);
        if (fov_d > g_fov_ndc) continue;

        float adx = fabsf(dx);
        float ady = fabsf(dy);

        /* мёртвая зона: цель уже в прицеле — не трогаем */
        if (adx < AIM_DEADZONE_NDC && ady < AIM_DEADZONE_NDC) continue;

        /* приоритет: близко к центру, потом дистанция */
        float score = fov_d + 0.01f * b->dist;
        if (score < best_score) {
            best_score = score;
            best_idx = i;
            best_bone = head;
            best_dx = dx;
            best_dy = dy;
        }
    }

    if (best_idx < 0) {
        if (out_reason) *out_reason = "no_candidate";
        return 0;
    }

    out->target.owner_id = (owner_ids && best_idx < AIM_MAX_TARGETS) ? owner_ids[best_idx] : -1;
    out->target.bone_key = best_bone.key;
    out->target.dx_ndc   = best_dx;
    out->target.dy_ndc   = best_dy;
    out->target.dist_m   = boxes[best_idx].dist;
    out->target.hp       = boxes[best_idx].hp;
    out->target.team_rel = boxes[best_idx].rel;
    out->have_target     = 1;

    (void)teams;
    (void)hps;
    if (out_reason) *out_reason = "ok";
    return 1;
}

void aim_emit(const AimState *st) {
    if (!st || !st->enabled) return;
    if (!st->have_target) return;
    printf("A %d %d %.4f %.4f %.4f %d %d\n",
           st->target.owner_id,
           st->target.bone_key,
           st->target.dx_ndc,
           st->target.dy_ndc,
           st->target.dist_m,
           st->target.hp,
           st->target.team_rel);
}