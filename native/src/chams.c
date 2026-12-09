#include "chams.h"
#include "game.h"
#include "mem.h"
#include "offsets.h"

#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define CHAMS_MAGIC_MESH  0x4853454Du
#define CHAMS_MAGIC_FRAME 0x4D524643u

#define MAX_CACHED_MESHES 64
#define MAX_CACHED_SMRS   64
#define MAX_CHAMS_BONES   96
#define MAX_HIER_NODES    512
#define MAX_FRAME_MODELS  32

typedef struct {
    uint64_t mesh_ptr;
    uint32_t bp_cnt;
    float bindposes[MAX_CHAMS_BONES * 16];
} MeshCacheEntry;

typedef struct {
    uint64_t smr;
    uint64_t h;
    uint32_t h_cnt;
    uint32_t bp_cnt;
    int16_t hier_idx[MAX_CHAMS_BONES];
} SmrCacheEntry;

typedef struct {
    uint64_t mesh_id;
    uint8_t rel;
    uint8_t nbones;
    float mats[MAX_CHAMS_BONES * 16];
} ChamsModelOut;

static int g_sock = -1;
static int g_capsule_uploaded = 0;
static MeshCacheEntry g_meshes[MAX_CACHED_MESHES];
static int g_nmeshes = 0;
static SmrCacheEntry g_smrs[MAX_CACHED_SMRS];
static int g_nsmrs = 0;

static float g_frame_vp[16];
static ChamsModelOut g_models[MAX_FRAME_MODELS];
static int g_nmodels = 0;

static int send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return 0;
        }
    }
    return 1;
}

int chams_connect(const char *abs_name) {
    if (!abs_name || !abs_name[0]) return 0;
    size_t nlen = strlen(abs_name);
    if (nlen > 90) return 0;
    chams_close();
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 0;

    struct timeval tv = { 0, 200000 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    addr.sun_path[0] = '\0';
    memcpy(addr.sun_path + 1, abs_name, nlen);
    socklen_t alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + nlen);

    if (connect(fd, (struct sockaddr *)&addr, alen) != 0) {
        close(fd);
        return 0;
    }
    g_sock = fd;
    g_capsule_uploaded = 0;
    g_nmeshes = 0;
    g_nsmrs = 0;
    return 1;
}

void chams_close(void) {
    if (g_sock >= 0) {
        close(g_sock);
        g_sock = -1;
    }
    g_capsule_uploaded = 0;
    g_nmeshes = 0;
    g_nsmrs = 0;
}

int chams_connected(void) {
    return g_sock >= 0;
}

static void trs_to_mat4(const float *trs, float *m) {
    float tx = trs[0], ty = trs[1], tz = trs[2];
    float x = trs[4], y = trs[5], z = trs[6], w = trs[7];
    float sx = trs[8], sy = trs[9], sz = trs[10];

    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, yz = y * z;
    float wx = w * x, wy = w * y, wz = w * z;

    m[0]  = (1.f - 2.f * (yy + zz)) * sx;
    m[1]  = (2.f * (xy + wz)) * sx;
    m[2]  = (2.f * (xz - wy)) * sx;
    m[3]  = 0.f;

    m[4]  = (2.f * (xy - wz)) * sy;
    m[5]  = (1.f - 2.f * (xx + zz)) * sy;
    m[6]  = (2.f * (yz + wx)) * sy;
    m[7]  = 0.f;

    m[8]  = (2.f * (xz + wy)) * sz;
    m[9]  = (2.f * (yz - wx)) * sz;
    m[10] = (1.f - 2.f * (xx + yy)) * sz;
    m[11] = 0.f;

    m[12] = tx; m[13] = ty; m[14] = tz; m[15] = 1.f;
}

static void mul_mat4(const float *a, const float *b, float *out) {
    float r[16];
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            r[col * 4 + row] = a[0 * 4 + row] * b[col * 4 + 0]
                             + a[1 * 4 + row] * b[col * 4 + 1]
                             + a[2 * 4 + row] * b[col * 4 + 2]
                             + a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    memcpy(out, r, 64);
}

static const MeshCacheEntry *get_or_upload_mesh(uint64_t mesh, uint32_t bp_cnt) {
    for (int i = 0; i < g_nmeshes; i++) {
        if (g_meshes[i].mesh_ptr == mesh && g_meshes[i].bp_cnt == bp_cnt) {
            return &g_meshes[i];
        }
    }
    if (g_nmeshes >= MAX_CACHED_MESHES) {
        g_nmeshes = 0;
    }

    uint64_t p28 = rd64(mesh + 0x28);
    if (!heap_ptr(p28)) return NULL;

    uint32_t vcnt = rd32(p28 + 0x78);
    uint32_t s0 = rd32(p28 + 0x48);
    uint32_t total = rd32(p28 + 0x80);
    uint64_t vd = rd64(p28 + 0x98);
    uint64_t ib = rd64(p28 + 0xa0);
    uint32_t ib_bytes = rd32(p28 + 0xb0);
    uint64_t bp_ptr = rd64(p28 + 0xe8);

    if (vcnt == 0 || vcnt > 32768 || s0 < 12 || s0 > 128) return NULL;
    if (ib_bytes < 6 || (ib_bytes & 1u) != 0) return NULL;
    uint32_t icnt = ib_bytes / 2;
    if (icnt > 98304) return NULL;
    if (!heap_ptr(vd) || !heap_ptr(ib) || !heap_ptr(bp_ptr)) return NULL;

    uint32_t off1 = (vcnt * s0 + 15u) & ~15u;
    uint32_t off2 = off1 + ((vcnt * 4u + 15u) & ~15u);
    if (total < off2 + vcnt * 32u || total > (8u << 20)) return NULL;

    uint8_t *raw_vd = malloc(total);
    uint8_t *raw_ib = malloc(ib_bytes);
    uint8_t *packed_vb = malloc((size_t)vcnt * 32u);
    if (!raw_vd || !raw_ib || !packed_vb) {
        free(raw_vd); free(raw_ib); free(packed_vb);
        return NULL;
    }

    MeshCacheEntry *entry = &g_meshes[g_nmeshes];
    if (!rdmem(vd, raw_vd, total) || !rdmem(ib, raw_ib, ib_bytes) ||
        !rdmem(bp_ptr, entry->bindposes, (size_t)bp_cnt * 64u)) {
        free(raw_vd); free(raw_ib); free(packed_vb);
        return NULL;
    }

    for (uint32_t v = 0; v < vcnt; v++) {
        uint8_t *dst = packed_vb + (size_t)v * 32u;
        const float *pos = (const float *)(raw_vd + (size_t)v * s0);
        const float *w = (const float *)(raw_vd + off2 + (size_t)v * 32u);
        const uint32_t *bi = (const uint32_t *)(raw_vd + off2 + (size_t)v * 32u + 16u);
        memcpy(dst, pos, 12);
        memcpy(dst + 12, w, 16);
        dst[28] = (uint8_t)(bi[0] < bp_cnt ? bi[0] : 0);
        dst[29] = (uint8_t)(bi[1] < bp_cnt ? bi[1] : 0);
        dst[30] = (uint8_t)(bi[2] < bp_cnt ? bi[2] : 0);
        dst[31] = (uint8_t)(bi[3] < bp_cnt ? bi[3] : 0);
    }

    struct {
        uint32_t magic;
        uint64_t mesh_id;
        uint32_t vcnt;
        uint32_t icnt;
    } __attribute__((packed)) hdr = { CHAMS_MAGIC_MESH, mesh, vcnt, icnt };

    int ok = send_all(g_sock, &hdr, sizeof(hdr))
          && send_all(g_sock, packed_vb, (size_t)vcnt * 32u)
          && send_all(g_sock, raw_ib, ib_bytes);

    free(raw_vd);
    free(raw_ib);
    free(packed_vb);

    if (!ok) {
        chams_close();
        return NULL;
    }

    entry->mesh_ptr = mesh;
    entry->bp_cnt = bp_cnt;
    g_nmeshes++;
    return entry;
}

static const SmrCacheEntry *get_or_resolve_smr(uint64_t smr, uint64_t any_bone_tf, uint32_t bp_cnt) {
    uint64_t nat = rd64(any_bone_tf + 0x10);
    if (!heap_ptr(nat)) return NULL;
    uint64_t h = rd64(nat + OFF_NAT_HIER);
    if (!heap_ptr(h)) return NULL;
    uint32_t h_cnt = rd32(h + 0x10);
    if (h_cnt == 0 || h_cnt > MAX_HIER_NODES) return NULL;

    for (int i = 0; i < g_nsmrs; i++) {
        if (g_smrs[i].smr == smr && g_smrs[i].h == h &&
            g_smrs[i].h_cnt == h_cnt && g_smrs[i].bp_cnt == bp_cnt) {
            return &g_smrs[i];
        }
    }

    uint64_t smr_ids_ptr = rd64(smr + 0x1f8);
    if (!heap_ptr(smr_ids_ptr)) return NULL;
    int32_t smr_ids[MAX_CHAMS_BONES];
    if (!rdmem(smr_ids_ptr, smr_ids, (size_t)bp_cnt * 4u)) return NULL;

    uint64_t root = nat;
    for (int steps = 0; steps < 32; steps++) {
        uint64_t p = rd64(root + 0x68);
        if (!heap_ptr(p) || rd64(p + OFF_NAT_HIER) != h) break;
        root = p;
    }

    uint64_t q[MAX_HIER_NODES];
    int32_t q_id[MAX_HIER_NODES];
    int16_t q_idx[MAX_HIER_NODES];
    int qh = 0, qt = 0;
    q[qt++] = root;
    while (qh < qt && qt < MAX_HIER_NODES) {
        uint64_t cur = q[qh];
        q_id[qh] = (int32_t)rd32(cur + 0x08);
        int32_t idx = (int32_t)rd32(cur + OFF_NAT_IDX);
        q_idx[qh] = (idx >= 0 && idx < (int32_t)h_cnt) ? (int16_t)idx : -1;
        qh++;

        uint64_t ch = rd64(cur + 0x48);
        uint32_t cc = rd32(cur + 0x58);
        if (heap_ptr(ch) && cc > 0 && cc <= 64) {
            uint64_t cbuf[64];
            if (rdmem(ch, cbuf, (size_t)cc * 8u)) {
                for (uint32_t c = 0; c < cc && qt < MAX_HIER_NODES; c++) {
                    if (heap_ptr(cbuf[c])) q[qt++] = cbuf[c];
                }
            }
        }
    }

    int slot = (g_nsmrs < MAX_CACHED_SMRS) ? g_nsmrs++ : (int)((smr >> 4) % MAX_CACHED_SMRS);
    SmrCacheEntry *e = &g_smrs[slot];
    e->smr = smr;
    e->h = h;
    e->h_cnt = h_cnt;
    e->bp_cnt = bp_cnt;
    for (uint32_t b = 0; b < bp_cnt; b++) {
        e->hier_idx[b] = -1;
        for (int k = 0; k < qh; k++) {
            if (q_id[k] == smr_ids[b]) {
                e->hier_idx[b] = q_idx[k];
                break;
            }
        }
    }
    return e;
}

static void compute_world_mat(int idx, uint32_t h_cnt, const float *trsx, const int32_t *parents,
                              float *wmats, uint8_t *done, int depth) {
    if (done[idx]) return;
    float local[16];
    trs_to_mat4(trsx + (size_t)idx * 12u, local);
    int p = parents[idx];
    if (p >= 0 && p < (int)h_cnt && p != idx && depth < 32) {
        compute_world_mat(p, h_cnt, trsx, parents, wmats, done, depth + 1);
        mul_mat4(wmats + (size_t)p * 16u, local, wmats + (size_t)idx * 16u);
    } else {
        memcpy(wmats + (size_t)idx * 16u, local, 64);
    }
    done[idx] = 1;
}

void chams_begin_frame(const float *vp) {
    g_nmodels = 0;
    if (vp) memcpy(g_frame_vp, vp, 64);
}

void chams_set_vp(const float *vp) {
    if (vp) memcpy(g_frame_vp, vp, 64);
}

void chams_reset_caches(void) {
    g_nmeshes = 0;
    g_nsmrs = 0;
}

#define CAPSULE_MESH_ID 0xCAFE0001ULL
#define CAPSULE_SEGS    14

static int ensure_capsule_mesh(void) {
    if (g_capsule_uploaded) return 1;
    if (g_sock < 0) return 0;

    /* 14 segments: 0..12 tapered capsules (8 slices x 4 rings), 13 = head sphere */
    const int SLICES = 10;
    const int RINGS = 5; /* y=0 (r*0.5), y=0.15 (r), y=0.5 (r), y=0.85 (r), y=1.0 (r*0.5) */
    const int vp_seg = SLICES * RINGS + 2;
    const int ip_seg = (SLICES * 2 + (RINGS - 1) * SLICES * 2) * 3;
    const uint32_t vcnt = CAPSULE_SEGS * vp_seg;
    const uint32_t icnt = CAPSULE_SEGS * ip_seg;

    uint8_t *vb = malloc((size_t)vcnt * 32u);
    uint16_t *ib = malloc((size_t)icnt * 2u);
    if (!vb || !ib) { free(vb); free(ib); return 0; }

    static const float ring_y[5] = { 0.02f, 0.16f, 0.50f, 0.84f, 0.98f };
    static const float ring_r[5] = { 0.55f, 1.00f, 0.96f, 1.00f, 0.55f };
    static const float head_y[5] = { 0.05f, 0.25f, 0.50f, 0.75f, 0.95f };
    static const float head_r[5] = { 0.60f, 0.92f, 1.00f, 0.92f, 0.60f };

    uint32_t vi = 0, ii = 0;
    for (int seg = 0; seg < CAPSULE_SEGS; seg++) {
        uint16_t base_v = (uint16_t)vi;
        const float *ry = (seg == 3) ? head_y : ring_y;
        const float *rr = (seg == 3) ? head_r : ring_r;

        for (int r = 0; r < RINGS; r++) {
            for (int s = 0; s < SLICES; s++) {
                float a = (float)s * (6.2831853f / (float)SLICES);
                float pos[3] = { cosf(a) * rr[r], ry[r], sinf(a) * rr[r] };
                float w[4] = { 1.f, 0.f, 0.f, 0.f };
                uint8_t *dst = vb + (size_t)vi * 32u;
                memcpy(dst, pos, 12);
                memcpy(dst + 12, w, 16);
                dst[28] = (uint8_t)seg; dst[29] = 0; dst[30] = 0; dst[31] = 0;
                vi++;
            }
        }
        /* bottom & top pole vertices */
        float pb[3] = { 0.f, 0.f, 0.f }, pt[3] = { 0.f, 1.f, 0.f };
        float w1[4] = { 1.f, 0.f, 0.f, 0.f };
        uint16_t vbot = (uint16_t)vi;
        memcpy(vb + (size_t)vi * 32u, pb, 12);
        memcpy(vb + (size_t)vi * 32u + 12, w1, 16);
        vb[(size_t)vi * 32u + 28] = (uint8_t)seg;
        vb[(size_t)vi * 32u + 29] = vb[(size_t)vi * 32u + 30] = vb[(size_t)vi * 32u + 31] = 0;
        vi++;

        uint16_t vtop = (uint16_t)vi;
        memcpy(vb + (size_t)vi * 32u, pt, 12);
        memcpy(vb + (size_t)vi * 32u + 12, w1, 16);
        vb[(size_t)vi * 32u + 28] = (uint8_t)seg;
        vb[(size_t)vi * 32u + 29] = vb[(size_t)vi * 32u + 30] = vb[(size_t)vi * 32u + 31] = 0;
        vi++;

        for (int s = 0; s < SLICES; s++) {
            int sn = (s + 1) % SLICES;
            ib[ii++] = vbot; ib[ii++] = (uint16_t)(base_v + sn); ib[ii++] = (uint16_t)(base_v + s);
            uint16_t top_r = (uint16_t)(base_v + (RINGS - 1) * SLICES);
            ib[ii++] = vtop; ib[ii++] = (uint16_t)(top_r + s); ib[ii++] = (uint16_t)(top_r + sn);
        }
        for (int r = 0; r < RINGS - 1; r++) {
            uint16_t r0 = (uint16_t)(base_v + r * SLICES);
            uint16_t r1 = (uint16_t)(base_v + (r + 1) * SLICES);
            for (int s = 0; s < SLICES; s++) {
                int sn = (s + 1) % SLICES;
                ib[ii++] = (uint16_t)(r0 + s);  ib[ii++] = (uint16_t)(r0 + sn); ib[ii++] = (uint16_t)(r1 + s);
                ib[ii++] = (uint16_t)(r0 + sn); ib[ii++] = (uint16_t)(r1 + sn); ib[ii++] = (uint16_t)(r1 + s);
            }
        }
    }

    struct {
        uint32_t magic;
        uint64_t mesh_id;
        uint32_t vcnt;
        uint32_t icnt;
    } __attribute__((packed)) hdr = { CHAMS_MAGIC_MESH, CAPSULE_MESH_ID, vi, ii };

    int ok = send_all(g_sock, &hdr, sizeof(hdr))
          && send_all(g_sock, vb, (size_t)vi * 32u)
          && send_all(g_sock, ib, (size_t)ii * 2u);
    free(vb);
    free(ib);
    if (!ok) {
        chams_close();
        return 0;
    }
    g_capsule_uploaded = 1;
    return 1;
}

static void build_seg_mat(const float *a, const float *b, float radius, float *m) {
    float dy[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float len = sqrtf(dy[0] * dy[0] + dy[1] * dy[1] + dy[2] * dy[2]);
    if (len < 1e-4f) { memset(m, 0, 64); return; }
    float up[3] = { dy[0] / len, dy[1] / len, dy[2] / len };
    float ref[3] = { (fabsf(up[0]) < 0.9f) ? 1.f : 0.f, (fabsf(up[0]) < 0.9f) ? 0.f : 1.f, 0.f };
    float rx[3] = {
        up[1] * ref[2] - up[2] * ref[1],
        up[2] * ref[0] - up[0] * ref[2],
        up[0] * ref[1] - up[1] * ref[0]
    };
    float rlen = sqrtf(rx[0] * rx[0] + rx[1] * rx[1] + rx[2] * rx[2]);
    if (rlen < 1e-5f) { memset(m, 0, 64); return; }
    rx[0] /= rlen; rx[1] /= rlen; rx[2] /= rlen;
    float rz[3] = {
        rx[1] * up[2] - rx[2] * up[1],
        rx[2] * up[0] - rx[0] * up[2],
        rx[0] * up[1] - rx[1] * up[0]
    };
    m[0] = rx[0] * radius; m[1] = rx[1] * radius; m[2] = rx[2] * radius; m[3] = 0.f;
    m[4] = dy[0];          m[5] = dy[1];          m[6] = dy[2];          m[7] = 0.f;
    m[8] = rz[0] * radius; m[9] = rz[1] * radius; m[10] = rz[2] * radius; m[11] = 0.f;
    m[12] = a[0];          m[13] = a[1];          m[14] = a[2];          m[15] = 1.f;
}

static int add_capsule_fallback(uint64_t entries, uint32_t dcnt, int rel) {
    if (!ensure_capsule_mesh()) return 0;
    uint8_t buf[64 * 24];
    if (!rdmem(entries + 0x20, buf, (size_t)dcnt * 24u)) return 0;

    float bpos[21][3];
    uint8_t have[21] = {0};
    for (uint32_t e = 0; e < dcnt; e++) {
        if (*(int32_t *)(buf + e * 24u) < 0) continue;
        int32_t key = *(int32_t *)(buf + e * 24u + 0x08);
        if (key < 0 || key > 20) continue;
        uint64_t tf = *(uint64_t *)(buf + e * 24u + 0x10);
        if (read_tf_pos_world(tf, bpos[key])) have[key] = 1;
    }

    static const int segs[CAPSULE_SEGS][2] = {
        {0, 7}, {7, 8}, {8, 9}, {9, 10},
        {8, 13}, {13, 15}, {15, 17},
        {8, 14}, {14, 16}, {16, 18},
        {1, 3}, {3, 5},
        {2, 4}, {4, 6}
    };
    static const float rads[CAPSULE_SEGS] = {
        0.145f, 0.165f, 0.070f, 0.115f,
        0.065f, 0.052f, 0.042f,
        0.065f, 0.052f, 0.042f,
        0.075f, 0.055f,
        0.075f, 0.055f
    };

    ChamsModelOut *out = &g_models[g_nmodels];
    out->mesh_id = CAPSULE_MESH_ID;
    out->rel = (uint8_t)rel;
    out->nbones = CAPSULE_SEGS;
    int valid_segs = 0;
    for (int s = 0; s < CAPSULE_SEGS; s++) {
        int a = segs[s][0], b = segs[s][1];
        if (have[a] && have[b]) {
            float p1[3] = { bpos[b][0], bpos[b][1], bpos[b][2] };
            if (s == 3) {
                /* Extend head sphere above bone 10 center */
                p1[0] += (bpos[b][0] - bpos[a][0]) * 0.9f;
                p1[1] += (bpos[b][1] - bpos[a][1]) * 0.9f + 0.06f;
                p1[2] += (bpos[b][2] - bpos[a][2]) * 0.9f;
            }
            build_seg_mat(bpos[a], p1, rads[s], out->mats + (size_t)s * 16u);
            valid_segs++;
        } else {
            memset(out->mats + (size_t)s * 16u, 0, 64);
        }
    }
    if (valid_segs >= 4) {
        g_nmodels++;
        return 1;
    }
    return 0;
}

void chams_add_player(uint64_t odq, int rel) {
    if (g_sock < 0 || g_nmodels >= MAX_FRAME_MODELS) return;
    uint64_t cpa = rd64(odq + OFF_ODQ_CPA);
    if (!heap_ptr(cpa)) return;
    uint64_t gaio = rd64(cpa + OFF_CPA_GAIO);
    if (!heap_ptr(gaio)) return;
    uint32_t len = rd32(gaio + 0x18);
    if (len == 0 || len > 64) return;
    uint64_t comps[64];
    if (!rdmem(gaio + 0x20, comps, (size_t)len * 8u)) return;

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
        uint32_t dcnt = heap_ptr(dict) ? rd32(dict + OFF_DICT_COUNT) : 0;
        if (dcnt == 0 || dcnt > 64) { dict = bones; dcnt = rd32(dict + OFF_DICT_COUNT); }
        if (dcnt == 0 || dcnt > 64) continue;
        uint64_t entries = rd64(dict + OFF_DICT_ENTRIES);
        if (!heap_ptr(entries)) continue;
        uint64_t tf = 0;
        for (uint32_t e = 0; e < dcnt; e++) {
            if ((int32_t)rd32(entries + 0x20 + (size_t)e * 24u) >= 0) {
                tf = rd64(entries + 0x20 + (size_t)e * 24u + 0x10);
                if (heap_ptr(tf)) break;
            }
        }
        if (!heap_ptr(tf)) continue;

        uint64_t chr = rd64(cb + 0x38);
        uint64_t smr = heap_ptr(chr) ? rd64(chr + 0x10) : 0;
        uint64_t mesh = heap_ptr(smr) ? rd64(smr + 0x1e8) : 0;
        uint64_t p28 = heap_ptr(mesh) ? rd64(mesh + 0x28) : 0;
        uint32_t bp_cnt = heap_ptr(p28) ? rd32(p28 + 0xf8) : 0;
        uint32_t smr_cnt = heap_ptr(smr) ? rd32(smr + 0x208) : 0;

        if (bp_cnt > 0 && bp_cnt == smr_cnt && bp_cnt <= MAX_CHAMS_BONES) {
            const MeshCacheEntry *mc = get_or_upload_mesh(mesh, bp_cnt);
            const SmrCacheEntry *sc = mc ? get_or_resolve_smr(smr, tf, bp_cnt) : NULL;
            if (mc && sc) {
                uint64_t trsx_ptr = rd64(sc->h + OFF_HIER_TRSX);
                uint64_t par_ptr = rd64(sc->h + 0x20);
                float trsx[MAX_HIER_NODES * 12];
                int32_t parents[MAX_HIER_NODES];
                if (heap_ptr(trsx_ptr) && heap_ptr(par_ptr) &&
                    rdmem(trsx_ptr, trsx, (size_t)sc->h_cnt * 48u) &&
                    rdmem(par_ptr, parents, (size_t)sc->h_cnt * 4u)) {
                    float wmats[MAX_HIER_NODES * 16];
                    uint8_t done[MAX_HIER_NODES];
                    memset(done, 0, sc->h_cnt);

                    ChamsModelOut *out = &g_models[g_nmodels];
                    out->mesh_id = mesh;
                    out->rel = (uint8_t)rel;
                    out->nbones = (uint8_t)bp_cnt;
                    for (uint32_t b = 0; b < bp_cnt; b++) {
                        int idx = sc->hier_idx[b];
                        if (idx >= 0 && idx < (int)sc->h_cnt) {
                            compute_world_mat(idx, sc->h_cnt, trsx, parents, wmats, done, 0);
                            mul_mat4(wmats + (size_t)idx * 16u, mc->bindposes + (size_t)b * 16u,
                                     out->mats + (size_t)b * 16u);
                        } else {
                            memset(out->mats + (size_t)b * 16u, 0, 64);
                        }
                    }
                    g_nmodels++;
                    return;
                }
            }
        }

        if (add_capsule_fallback(entries, dcnt, rel)) return;
    }
}

void chams_end_frame(void) {
    if (g_sock < 0) return;
    struct {
        uint32_t magic;
        float vp[16];
        uint32_t n_models;
    } __attribute__((packed)) hdr;
    hdr.magic = CHAMS_MAGIC_FRAME;
    memcpy(hdr.vp, g_frame_vp, 64);
    hdr.n_models = (uint32_t)g_nmodels;

    if (!send_all(g_sock, &hdr, sizeof(hdr))) {
        chams_close();
        return;
    }
    for (int i = 0; i < g_nmodels; i++) {
        struct {
            uint64_t mesh_id;
            uint8_t rel;
            uint8_t nbones;
            uint16_t pad;
        } __attribute__((packed)) mhdr = {
            g_models[i].mesh_id, g_models[i].rel, g_models[i].nbones, 0
        };
        if (!send_all(g_sock, &mhdr, sizeof(mhdr)) ||
            !send_all(g_sock, g_models[i].mats, (size_t)g_models[i].nbones * 64u)) {
            chams_close();
            return;
        }
    }
}
