#include "game.h"
#include "mem.h"
#include "offsets.h"

#include <math.h>
#include <stdlib.h>

int view_ok(const float *m, float *pos) {
    for (int i = 0; i < 16; i++) if (!isfinite(m[i])) return 0;
    if (fabsf(m[3]) > 2e-3f || fabsf(m[7]) > 2e-3f || fabsf(m[11]) > 2e-3f) return 0;
    if (fabsf(m[15] - 1.f) > 2e-3f) return 0;
    for (int c = 0; c < 3; c++) {
        float x = m[c * 4], y = m[c * 4 + 1], z = m[c * 4 + 2];
        if (fabsf(sqrtf(x * x + y * y + z * z) - 1.f) > 3e-2f) return 0;
    }
    if (fabsf(m[0] * m[4] + m[1] * m[5] + m[2] * m[6]) > 3e-2f) return 0;
    if (fabsf(m[0] * m[8] + m[1] * m[9] + m[2] * m[10]) > 3e-2f) return 0;
    if (fabsf(m[4] * m[8] + m[5] * m[9] + m[6] * m[10]) > 3e-2f) return 0;

    float t[3] = { m[12], m[13], m[14] };
    pos[0] = -(m[0] * t[0] + m[1] * t[1] + m[2] * t[2]);
    pos[1] = -(m[4] * t[0] + m[5] * t[1] + m[6] * t[2]);
    pos[2] = -(m[8] * t[0] + m[9] * t[1] + m[10] * t[2]);
    return isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2])
        && fabsf(pos[0]) < 5000.f && fabsf(pos[1]) < 5000.f && fabsf(pos[2]) < 5000.f;
}

int vp_ok(const float *m) {
    float sum = 0.f;
    for (int i = 0; i < 16; i++) {
        if (!isfinite(m[i])) return 0;
        sum += fabsf(m[i]);
    }
    return sum > 0.1f;
}

int find_kmc(uint64_t k_kmc, uint64_t k_cam, uint64_t *out_kmc, uint64_t *out_cam, uint64_t *out_cnat) {
    if (!k_kmc || !k_cam) return 0;
    const size_t CH = 4u << 20;
    unsigned char *buf = malloc(CH);
    if (!buf) return 0;

    int found = 0;
    for (int i = 0; i < g_nregs && !found; i++) {
        if (!g_regs[i].rw) continue;
        uint64_t len = g_regs[i].e - g_regs[i].s;
        if (len > (256ull << 20)) len = 256ull << 20;
        for (uint64_t off = 0; off + 8 <= len && !found; off += CH - 8) {
            size_t want = CH;
            if (off + want > len) want = len - off;
            if (!rdmem(g_regs[i].s + off, buf, want)) break;
            for (size_t p = 0; p + 8 <= want; p += 8) {
                if (*(uint64_t *)(buf + p) != k_kmc) continue;
                uint64_t kmc = g_regs[i].s + off + p;
                if (rd64(kmc + 0x08) != 0) continue;
                uint64_t cam = rd64(kmc + OFF_KMC_CAMERA);
                if (!heap_ptr(cam) || rd64(cam) != k_cam) continue;
                uint64_t cnat = rd64(cam + OFF_CAM_NATIVE);
                if (!heap_ptr(cnat)) continue;
                float mat[48], pos[3];
                if (!rdmem(cnat + OFF_CNAT_VIEW, mat, sizeof mat)) continue;
                if (!view_ok(mat, pos) || !vp_ok(mat + 32)) continue;
                if (fabsf(pos[0]) + fabsf(pos[1]) + fabsf(pos[2]) < 0.05f) continue;
                *out_kmc = kmc;
                *out_cam = cam;
                *out_cnat = cnat;
                found = 1;
                break;
            }
            if (want < CH) break;
        }
    }
    free(buf);
    return found;
}

int project_world(const float *vp, float x, float y, float z, float *nx, float *ny) {
    float cx = vp[0] * x + vp[4] * y + vp[8]  * z + vp[12];
    float cy = vp[1] * x + vp[5] * y + vp[9]  * z + vp[13];
    float cw = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
    if (cw <= 0.35f) return 0;
    *nx = cx / cw;
    *ny = cy / cw;
    return isfinite(*nx) && isfinite(*ny);
}

int read_bwol(uint64_t ggk, uint64_t k_ggk, uint64_t *out_arr, uint32_t *out_cnt) {
    if (!heap_ptr(ggk) || rd64(ggk) != k_ggk) return 0;
    if (rd64(ggk + 0x08) != 0) return 0;
    uint64_t nba = rd64(ggk + OFF_GGK_NBA);
    if (!heap_ptr(nba)) return 0;
    uint64_t ibc = rd64(nba + OFF_NBA_IBC);
    if (!heap_ptr(ibc)) return 0;
    uint64_t bwol = rd64(ibc + OFF_IBC_BWOL);
    if (!heap_ptr(bwol)) return 0;
    uint64_t arr = rd64(bwol + OFF_BWOL_ITEMS);
    uint32_t cnt = rd32(bwol + OFF_BWOL_COUNT);
    if (!heap_ptr(arr) || cnt > MAX_BWOL) return 0;
    uint32_t cap = rd32(arr + 0x18);
    if (cap > 4096 || cnt > cap) return 0;
    *out_arr = arr;
    *out_cnt = cnt;
    return 1;
}

int find_ggk(uint64_t k_ggk, uint64_t k_odq, uint64_t *out_ggk) {
    if (!k_ggk) return 0;
    const size_t CH = 4u << 20;
    unsigned char *buf = malloc(CH);
    if (!buf) return 0;

    uint64_t best_ggk = 0;
    int best_score = -1;
    for (int i = 0; i < g_nregs; i++) {
        if (!g_regs[i].rw) continue;
        uint64_t len = g_regs[i].e - g_regs[i].s;
        if (len > (256ull << 20)) len = 256ull << 20;
        for (uint64_t off = 0; off + 8 <= len; off += CH - 8) {
            size_t want = CH;
            if (off + want > len) want = len - off;
            if (!rdmem(g_regs[i].s + off, buf, want)) break;
            for (size_t p = 0; p + 8 <= want; p += 8) {
                if (*(uint64_t *)(buf + p) != k_ggk) continue;
                uint64_t cand = g_regs[i].s + off + p;
                uint64_t arr = 0;
                uint32_t cnt = 0;
                if (!read_bwol(cand, k_ggk, &arr, &cnt)) continue;
                int score = (int)cnt;
                if (cnt > 0 && k_odq) {
                    int nodq = 0;
                    uint64_t objs[MAX_BWOL];
                    if (rdmem(arr + 0x20, objs, (size_t)cnt * 8)) {
                        for (uint32_t j = 0; j < cnt; j++) {
                            if (heap_ptr(objs[j]) && rd64(objs[j]) == k_odq) nodq++;
                        }
                    }
                    score += nodq * 100;
                }
                if (score > best_score) {
                    best_score = score;
                    best_ggk = cand;
                }
            }
            if (want < CH) break;
        }
    }
    free(buf);
    if (best_ggk) {
        *out_ggk = best_ggk;
        return 1;
    }
    return 0;
}

static void quat_rotate_vec3(const float *q, const float *v, float *out) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float tx = 2.f * (y * v[2] - z * v[1]);
    float ty = 2.f * (z * v[0] - x * v[2]);
    float tz = 2.f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

int read_tf_pos_world(uint64_t tf, float *out_xyz) {
    if (!heap_ptr(tf)) return 0;
    uint64_t nat = rd64(tf + OFF_TF_NAT);
    if (!heap_ptr(nat)) return 0;
    uint64_t h = rd64(nat + OFF_NAT_HIER);
    int32_t idx = (int32_t)rd32(nat + OFF_NAT_IDX);
    if (!heap_ptr(h) || idx < 0 || idx >= 65536) return 0;
    uint64_t trsx = rd64(h + OFF_HIER_TRSX);
    uint64_t parents = rd64(h + 0x20);
    if (!heap_ptr(trsx)) return 0;

    float res[3];
    if (!rdmem(trsx + (uint64_t)idx * STRIDE_TRSX, res, 12)) return 0;

    if (heap_ptr(parents)) {
        int32_t p = (int32_t)rd32(parents + (uint64_t)idx * 4);
        int steps = 0;
        while (p >= 0 && p < 65536 && steps < 24) {
            float p_trs[12];
            if (!rdmem(trsx + (uint64_t)p * STRIDE_TRSX, p_trs, 48)) break;
            float scaled[3] = { res[0] * p_trs[8], res[1] * p_trs[9], res[2] * p_trs[10] };
            float rot[3];
            quat_rotate_vec3(p_trs + 4, scaled, rot);
            res[0] = p_trs[0] + rot[0];
            res[1] = p_trs[1] + rot[1];
            res[2] = p_trs[2] + rot[2];
            p = (int32_t)rd32(parents + (uint64_t)p * 4);
            steps++;
        }
    }

    out_xyz[0] = res[0];
    out_xyz[1] = res[1];
    out_xyz[2] = res[2];
    return isfinite(out_xyz[0]) && isfinite(out_xyz[1]) && isfinite(out_xyz[2])
        && fabsf(out_xyz[0]) < 2000.f && fabsf(out_xyz[1]) < 2000.f && fabsf(out_xyz[2]) < 2000.f;
}

int read_odq_pos(uint64_t odq, float *out_xyz) {
    uint64_t mtc = rd64(odq + OFF_ODQ_MTC);
    if (!heap_ptr(mtc)) return 0;
    return read_tf_pos_world(rd64(mtc + OFF_MTC_TF), out_xyz);
}

int read_odq_bones(uint64_t odq, const float *vp, Bone2D *out_bones, int max_bones) {
    uint64_t cpa = rd64(odq + OFF_ODQ_CPA);
    if (!heap_ptr(cpa)) return 0;
    uint64_t gaio = rd64(cpa + OFF_CPA_GAIO);
    if (!heap_ptr(gaio)) return 0;
    uint32_t len = rd32(gaio + 0x18);
    if (len == 0 || len > 64) return 0;
    uint64_t comps[64];
    if (!rdmem(gaio + 0x20, comps, (size_t)len * 8)) return 0;

    for (uint32_t i = 0; i < len; i++) {
        uint64_t comp = comps[i];
        if (!heap_ptr(comp)) continue;
        uint64_t bis = rd64(comp + OFF_FSK_BIS);
        if (!heap_ptr(bis)) continue;
        uint64_t cb = rd64(bis + OFF_BIS_BINDINGS);
        if (!heap_ptr(cb)) continue;
        uint64_t bones = rd64(cb + OFF_BINDINGS_BONES);
        if (!heap_ptr(bones)) continue;

        uint64_t dict = rd64(bones + 0x10);
        uint32_t cnt = heap_ptr(dict) ? rd32(dict + OFF_DICT_COUNT) : 0;
        if (cnt == 0 || cnt > 64) {
            dict = bones;
            cnt = rd32(dict + OFF_DICT_COUNT);
        }
        if (cnt == 0 || cnt > 64) continue;
        uint64_t entries = rd64(dict + OFF_DICT_ENTRIES);
        if (!heap_ptr(entries)) continue;

        uint8_t buf[64 * 24];
        if (!rdmem(entries + 0x20, buf, (size_t)cnt * 24)) continue;

        int nb = 0;
        for (uint32_t e = 0; e < cnt && nb < max_bones; e++) {
            int32_t hash = *(int32_t *)(buf + e * 24);
            if (hash < 0) continue;
            int32_t key = *(int32_t *)(buf + e * 24 + 0x08);
            if (key < 0 || key > 20) continue;
            uint64_t tf = *(uint64_t *)(buf + e * 24 + 0x10);
            float xyz[3], nx, ny;
            if (!read_tf_pos_world(tf, xyz)) continue;
            if (!project_world(vp, xyz[0], xyz[1], xyz[2], &nx, &ny)) continue;
            out_bones[nb].key = key;
            out_bones[nb].nx = nx;
            out_bones[nb].ny = ny;
            nb++;
        }
        if (nb > 0) return nb;
    }
    return 0;
}

int read_odq_hp(uint64_t odq) {
    uint64_t ydm = rd64(odq + OFF_ODQ_YDM);
    if (!heap_ptr(ydm)) return -1;
    uint16_t hp = rd16(ydm + OFF_YDM_HP);
    return (hp <= 1000) ? (int)hp : -1;
}

int read_odq_weapon(uint64_t odq) {
    uint64_t cpa = rd64(odq + OFF_ODQ_CPA);
    if (!heap_ptr(cpa)) return 0;
    uint64_t gaio = rd64(cpa + OFF_CPA_GAIO);
    if (!heap_ptr(gaio)) return 0;
    uint32_t len = rd32(gaio + 0x18);
    if (len == 0 || len > 64) return 0;
    uint64_t comps[64];
    if (!rdmem(gaio + 0x20, comps, (size_t)len * 8)) return 0;
    for (uint32_t i = 0; i < len; i++) {
        uint64_t comp = comps[i];
        if (!heap_ptr(comp)) continue;
        uint64_t uyg = rd64(comp + OFF_COMP_UYG);
        if (!heap_ptr(uyg)) continue;
        if (rd8(uyg + OFF_UYG_SLOT) > 12) continue;
        uint64_t jrx = rd64(uyg + OFF_UYG_JRX);
        if (!heap_ptr(jrx)) continue;
        uint8_t wid = rd8(jrx + OFF_JRX_WID);
        if (wid > 0 && wid < 120) return (int)wid;
    }
    return 0;
}

static void extract_uwa_nick(uint64_t uwa, char *out, int max_out) {
    out[0] = '\0';
    uint64_t uid_str = rd64(uwa + OFF_UWA_UID);
    uint64_t str_klass = heap_ptr(uid_str) ? rd64(uid_str) : 0;

    uint64_t prop_list = rd64(uwa + OFF_UWA_PROPS);
    if (heap_ptr(prop_list) && heap_ptr(str_klass)) {
        uint64_t p_items = rd64(prop_list + 0x10);
        uint32_t p_size = rd32(prop_list + 0x18);
        if (heap_ptr(p_items) && p_size > 0 && p_size <= 16) {
            uint64_t props[16];
            if (rdmem(p_items + 0x20, props, (size_t)p_size * 8)) {
                for (uint32_t k = 0; k < p_size; k++) {
                    uint64_t prop = props[k];
                    if (!heap_ptr(prop) || rd8(prop + OFF_JJW_TEAM) > 5) continue;
                    uint64_t s18 = rd64(prop + OFF_JJW_NICK);
                    if (!heap_ptr(s18) || rd64(s18) != str_klass) continue;
                    uint64_t s20 = rd64(prop + OFF_JJW_TAG);
                    if (s20 != 0 && (!heap_ptr(s20) || rd64(s20) != str_klass)) continue;
                    read_il2cpp_str(s18, out, max_out);
                    if (out[0] != '\0') return;
                }
            }
        }
    }

    if (heap_ptr(uid_str)) {
        read_il2cpp_str(uid_str, out, max_out);
    }
}

static int read_names_from_wip(uint64_t wip, ActorName *names, int max_names) {
    if (!heap_ptr(wip)) return 0;
    int n = 0;
    uint64_t offs[2] = { OFF_WIP_RCP, OFF_WIP_LIST };
    for (int oi = 0; oi < 2 && n == 0; oi++) {
        uint64_t list = rd64(wip + offs[oi]);
        if (!heap_ptr(list)) continue;
        uint64_t items = rd64(list + 0x10);
        uint32_t size = rd32(list + 0x18);
        if (!heap_ptr(items) || size == 0 || size > 64) continue;
        uint64_t arr[64];
        if (!rdmem(items + 0x20, arr, (size_t)size * 8)) continue;
        for (uint32_t i = 0; i < size && n < max_names; i++) {
            uint64_t uwa = arr[i];
            if (!heap_ptr(uwa)) continue;
            extract_uwa_nick(uwa, names[n].name, sizeof names[n].name);
            if (names[n].name[0] != '\0') {
                names[n].id0 = rd8(uwa + OFF_UWA_OWNER_ID);
                names[n].id1 = rd8(uwa + OFF_UWA_ID10);
                n++;
            }
        }
    }
    return n;
}

int read_ggk_names(uint64_t ggk, ActorName *names, int max_names) {
    int n = read_names_from_wip(rd64(ggk + OFF_GGK_WIP), names, max_names);
    if (n > 0) return n;

    uint64_t ylk = rd64(ggk + OFF_GGK_YLK);
    if (!heap_ptr(ylk)) return 0;
    uint64_t wuu = rd64(ylk + OFF_YLK_WUU);
    if (!heap_ptr(wuu)) return 0;

    uint64_t best_wip = 0;
    uint32_t best_tick = 0;
    for (uint64_t off = 0x10; off <= 0x48; off += 8) {
        uint64_t arr = rd64(wuu + off);
        if (!heap_ptr(arr)) continue;
        uint32_t len = rd32(arr + 0x18);
        if (len == 0 || len > 512) continue;
        uint64_t wips[512];
        if (!rdmem(arr + 0x20, wips, (size_t)len * 8)) continue;
        for (uint32_t i = 0; i < len; i++) {
            uint64_t wip = wips[i];
            if (!heap_ptr(wip)) continue;
            uint64_t list = rd64(wip + OFF_WIP_RCP);
            if (!heap_ptr(list)) continue;
            uint32_t size = rd32(list + 0x18);
            uint64_t items = rd64(list + 0x10);
            if (!heap_ptr(items) || size == 0 || size > 64) continue;
            uint32_t tick = rd32(wip + OFF_WIP_TICK);
            if (!best_wip || tick >= best_tick) {
                best_tick = tick;
                best_wip = wip;
            }
        }
        if (best_wip) break;
    }

    return read_names_from_wip(best_wip, names, max_names);
}
