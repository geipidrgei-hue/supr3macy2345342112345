#ifndef SUPREMACY_GAME_H
#define SUPREMACY_GAME_H

#include <stdint.h>

typedef struct {
    uint8_t id0;
    uint8_t id1;
    char name[48];
} ActorName;

#define MAX_BONES 36

typedef struct {
    int key;
    float nx;
    float ny;
} Bone2D;

typedef struct {
    int rel;
    int hp;
    int wid;
    float cx;
    float y1;
    float y2;
    float dist;
    char name[48];
    int nbones;
    Bone2D bones[MAX_BONES];
} EspBoxOut;

int view_ok(const float *m, float *pos);
int vp_ok(const float *m);
int find_kmc(uint64_t k_kmc, uint64_t k_cam, uint64_t *out_kmc, uint64_t *out_cam, uint64_t *out_cnat);
int project_world(const float *vp, float x, float y, float z, float *nx, float *ny);

int read_bwol(uint64_t ggk, uint64_t k_ggk, uint64_t *out_arr, uint32_t *out_cnt);
int find_ggk(uint64_t k_ggk, uint64_t k_odq, uint64_t *out_ggk);

int read_odq_pos(uint64_t odq, float *out_xyz);
int read_tf_pos_world(uint64_t tf, float *out_xyz);
int read_odq_hp(uint64_t odq);
int read_odq_weapon(uint64_t odq);
int read_odq_bones(uint64_t odq, const float *vp, Bone2D *out_bones, int max_bones);
int read_ggk_names(uint64_t ggk, ActorName *names, int max_names);

#endif
