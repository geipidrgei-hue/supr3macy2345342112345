#ifndef SUPREMACY_AIM_H
#define SUPREMACY_AIM_H

#include <stdint.h>

#define BONE_KEY_HEAD  10

/* Радиус мёртвой зоны в NDC: |dx|,|dy| меньше — цель считается "в прицеле". */
#define AIM_DEADZONE_NDC  0.002f

/* Максимальная дистанция цели, метры. */
#define AIM_MAX_DIST_M    150.0f

/* Лимит целей за кадр (защита от раздувания). */
#define AIM_MAX_TARGETS   64

typedef struct {
    int   owner_id;
    int   bone_key;
    float dx_ndc;
    float dy_ndc;
    float dist_m;
    int   hp;
    int   team_rel;   /* 0 enemy, 1 friendly, 2 unknown */
} AimTarget;

typedef struct {
    int        enabled;
    int        have_target;
    AimTarget  target;
} AimState;

void aim_init(void);
void aim_enable(int on);
int  aim_is_enabled(void);
void aim_set_params(int bone_key, float fov_ndc, float max_dist_m, int enemy_only);

/*
 * Выбор цели по кадру. Возвращает 1, если цель найдена.
 * Требует подтверждённой BONE_KEY_HEAD; иначе возвращает 0
 * и пишет причину в out_reason.
 */
int aim_select(const void *boxes, int nboxes,
               const float *vp,
               const float local_pos[3],
               const char *local_team_valid,
               const uint8_t *teams,
               const int *hps,
               const int *owner_ids,
               AimState *out,
               const char **out_reason);

/* Отрисовка/лог: печатает A-строку, если есть цель. */
void aim_emit(const AimState *st);

#endif