#define _GNU_SOURCE
#include "chams.h"
#include "game.h"
#include "head.h"
#include "humanize.h"
#include "mem.h"
#include "offsets.h"
#include "uinput_aim.h"

#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <time.h>
#include <unistd.h>

static void sort_boxes(EspBoxOut *out, int nout) {
    for (int i = 1; i < nout; i++) {
        EspBoxOut key = out[i];
        int kp = (key.rel == 0) ? 2 : (key.rel == 2 ? 1 : 0);
        int j = i - 1;
        while (j >= 0) {
            int jp = (out[j].rel == 0) ? 2 : (out[j].rel == 2 ? 1 : 0);
            if (jp < kp || (jp == kp && out[j].dist >= key.dist)) break;
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
}

static void poll_aim_cfg(AimState *aim_st, HumanizeState *hm) {
    static char rbuf[512];
    static int rlen = 0;
    ssize_t n = read(STDIN_FILENO, rbuf + rlen, sizeof(rbuf) - 1 - (size_t)rlen);
    if (n <= 0) return;
    rlen += (int)n;
    rbuf[rlen] = '\0';
    char *start = rbuf;
    char *nl;
    while ((nl = strchr(start, '\n')) != NULL) {
        *nl = '\0';
        int en = 0, bone = 10, smooth = 5, enemy_only = 1;
        float fov_ndc = 0.25f, dist = 100.0f;
        if (sscanf(start, "AIM %d %d %f %d %f %d",
                   &en, &bone, &fov_ndc, &smooth, &dist, &enemy_only) == 6) {
            aim_st->enabled = en ? 1 : 0;
            aim_enable(en);
            aim_set_params(bone, fov_ndc, dist, enemy_only);
            hm_enable(hm, en);
            if (smooth < 1) smooth = 1;
            if (smooth > 20) smooth = 20;
            hm->cfg.tau_x = 0.015f + (float)smooth * 0.012f;
            hm->cfg.tau_y = 0.020f + (float)smooth * 0.018f;
            if (!en) uinput_aim_release();
        }
        start = nl + 1;
    }
    int rem = rlen - (int)(start - rbuf);
    if (rem > 0) memmove(rbuf, start, (size_t)rem);
    rlen = rem;
}

int main(int argc, char **argv) {
    float fps = (argc >= 3) ? strtof(argv[2], NULL) : 60.0f;
    if (fps < 30.0f || fps > 240.0f) fps = 60.0f;
    const char *chams_sock = (argc >= 4) ? argv[3] : NULL;
    long frame_ns = (long)(1000000000.0 / fps);

    signal(SIGPIPE, SIG_IGN);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    setvbuf(stdout, NULL, _IOLBF, 0);
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);
    if (chams_sock && chams_sock[0]) chams_connect(chams_sock);

    if (!attach_game(GAME_PACKAGE)) return 5;

    const int tidxs[4] = { TIDX_CAMERA, TIDX_ODQ, TIDX_GGK, TIDX_KMC };
    uint64_t klasses[4] = {0};

    uint64_t kmc = 0, cam = 0, cnat = 0, ggk = 0;
    uint8_t local_team = 0;
    double next_resolve = 0, next_cam = 0, next_world = 0, last_non_empty = 0;
    int last_fg = -1;

    AimState aim_st;
    memset(&aim_st, 0, sizeof aim_st);
    aim_init();
    aim_enable(0);
    HumanizeState hm;
    hm_init(&hm);
    hm_enable(&hm, 0);
    double last_step_t = mono_now();
    double last_move_t = 0.0;
    int fg_ping = 0;

    for (;;) {
        poll_aim_cfg(&aim_st, &hm);
        if (!pid_alive(g_pid)) {
            printf("F 0\nS game exited\nN 0\n");
            fflush(stdout);
            last_fg = 0;
            memset(klasses, 0, sizeof klasses);
            kmc = cam = cnat = ggk = 0;
            local_team = 0;
            if (!attach_game(GAME_PACKAGE)) return 5;
            next_resolve = next_cam = next_world = last_non_empty = 0;
            continue;
        }

        int adj = 1000;
        if (!is_pid_foreground(g_pid, &adj)) {
            if (last_fg != 0 || (++fg_ping % 4 == 0)) {
                printf("F 0\nS bg adj=%d\nN 0\n", adj);
                fflush(stdout);
                last_fg = 0;
            }
            struct timespec bg_t = { 0, 250 * 1000 * 1000 };
            nanosleep(&bg_t, NULL);
            continue;
        }

        if (last_fg != 1 || (++fg_ping % 60 == 0)) {
            printf("F 1\n");
            last_fg = 1;
        }

        double now = mono_now();

        if ((!klasses[0] || !klasses[1] || !klasses[2] || !klasses[3]) && now >= next_resolve) {
            next_resolve = now + 1.0;
            load_maps();
            resolve_klasses(tidxs, klasses, 4);
            printf("S klasses cam=0x%llx odq=0x%llx ggk=0x%llx kmc=0x%llx\n",
                   (unsigned long long)klasses[0], (unsigned long long)klasses[1],
                   (unsigned long long)klasses[2], (unsigned long long)klasses[3]);
        }

        float cam_mat[48], cam_pos[3] = {0};
        int cam_ok = 0;
        if (heap_ptr(kmc) && rd64(kmc) == klasses[3] && rd64(kmc + OFF_KMC_CAMERA) == cam &&
            heap_ptr(cam) && rd64(cam) == klasses[0] && rd64(cam + OFF_CAM_NATIVE) == cnat &&
            heap_ptr(cnat) && rdmem(cnat + OFF_CNAT_VIEW, cam_mat, sizeof cam_mat) &&
            view_ok(cam_mat, cam_pos) && vp_ok(cam_mat + 32)) {
            cam_ok = 1;
        } else if (now >= next_cam && klasses[0] && klasses[3]) {
            next_cam = now + 0.7;
            kmc = cam = cnat = 0;
            load_maps();
            if (find_kmc(klasses[3], klasses[0], &kmc, &cam, &cnat)) {
                if (rdmem(cnat + OFF_CNAT_VIEW, cam_mat, sizeof cam_mat) &&
                    view_ok(cam_mat, cam_pos) && vp_ok(cam_mat + 32)) {
                    cam_ok = 1;
                    printf("S cam=0x%llx pos=%.2f,%.2f,%.2f\n",
                           (unsigned long long)cnat, cam_pos[0], cam_pos[1], cam_pos[2]);
                }
            } else {
                printf("S waiting for match camera\n");
            }
        }

        uint64_t arr = 0;
        uint32_t cnt = 0;
        int world_ok = 0;
        if (klasses[2] && read_bwol(ggk, klasses[2], &arr, &cnt)) {
            if (cnt > 0) {
                last_non_empty = now;
                world_ok = 1;
            } else if (now - last_non_empty < 1.5) {
                world_ok = 1;
            }
        }
        if (!world_ok && now >= next_world && klasses[2]) {
            next_world = now + 1.0;
            ggk = 0;
            local_team = 0;
            chams_reset_caches();
            if (find_ggk(klasses[2], klasses[1], &ggk)) {
                if (read_bwol(ggk, klasses[2], &arr, &cnt)) {
                    last_non_empty = now;
                    world_ok = 1;
                    printf("S world ggk=0x%llx cnt=%u\n", (unsigned long long)ggk, cnt);
                }
            }
        }

        if (cam_ok && world_ok && cnt > 0 && klasses[1]) {
            uint64_t objs[MAX_BWOL];
            uint64_t player_objs[MAX_PLAYERS];
            float pos[MAX_PLAYERS][3];
            float dist[MAX_PLAYERS];
            uint8_t is_local[MAX_PLAYERS] = {0};
            uint8_t team[MAX_PLAYERS] = {0};
            int hp[MAX_PLAYERS];
            int wid[MAX_PLAYERS];
            uint8_t owner_id[MAX_PLAYERS] = {0};
            int nplayers = 0, local_idx = -1;
            float best_cam_dist = 1e9f;

            ActorName actor_names[32];
            int n_names = read_ggk_names(ggk, actor_names, 32);

            if (rdmem(arr + 0x20, objs, (size_t)cnt * 8)) {
                for (uint32_t i = 0; i < cnt && nplayers < MAX_PLAYERS; i++) {
                    uint64_t obj = objs[i];
                    if (!heap_ptr(obj) || rd64(obj) != klasses[1]) continue;
                    if (!read_odq_pos(obj, pos[nplayers])) continue;
                    player_objs[nplayers] = obj;
                    is_local[nplayers] = (rd8(obj + OFF_ODQ_IS_LOCAL) == 1);
                    team[nplayers] = rd8(obj + OFF_ODQ_TEAM);
                    hp[nplayers] = read_odq_hp(obj);
                    wid[nplayers] = read_odq_weapon(obj);
                    owner_id[nplayers] = rd8(obj + OFF_ODQ_OWNER_ID);
                    if (is_local[nplayers]) local_idx = nplayers;

                    float dx = pos[nplayers][0] - cam_pos[0];
                    float dy = pos[nplayers][1] - cam_pos[1];
                    float dz = pos[nplayers][2] - cam_pos[2];
                    float d = sqrtf(dx * dx + dy * dy + dz * dz);
                    dist[nplayers] = d;
                    if (d < best_cam_dist) {
                        best_cam_dist = d;
                        if (local_idx < 0 && d < 2.2f) local_idx = nplayers;
                    }
                    nplayers++;
                }
            }

            if (local_idx >= 0 && team[local_idx] != 0) local_team = team[local_idx];

            EspBoxOut out[MAX_PLAYERS];
            int out_owner[MAX_PLAYERS];
            int nout = 0;
            const float *vp = cam_mat + 32;
            chams_begin_frame(vp);
            for (int i = 0; i < nplayers; i++) {
                if (i == local_idx || is_local[i] || dist[i] < 0.45f) continue;
                int rel = 2;
                if (local_team != 0 && team[i] != 0) {
                    rel = (team[i] == local_team) ? 1 : 0;
                }
                chams_add_player(player_objs[i], rel);
            }

            float fresh_mat[48], fresh_pos[3];
            if (rdmem(cnat + OFF_CNAT_VIEW, fresh_mat, sizeof fresh_mat) &&
                view_ok(fresh_mat, fresh_pos) && vp_ok(fresh_mat + 32)) {
                memcpy(cam_mat, fresh_mat, sizeof cam_mat);
            }
            chams_set_vp(vp);
            chams_end_frame();

            for (int i = 0; i < nplayers; i++) {
                if (i == local_idx || is_local[i] || dist[i] < 0.45f) continue;
                float x1, y1, x2, y2;
                int ok1 = project_world(vp, pos[i][0], pos[i][1], pos[i][2], &x1, &y1);
                int ok2 = project_world(vp, pos[i][0], pos[i][1] + PLAYER_HEIGHT_M, pos[i][2], &x2, &y2);
                if (!ok1 && !ok2) continue;
                if (!ok1) { x1 = x2; y1 = -1.5f; }
                if (!ok2) { x2 = x1; y2 = 1.5f; }
                float cx = 0.5f * (x1 + x2);
                if (cx < -2.0f || cx > 2.0f || y2 < -1.25f || y1 > 1.25f) continue;
                float h = y2 - y1;
                if (h < 0.008f || h > 8.0f) continue;

                int rel = 2;
                if (local_team != 0 && team[i] != 0) {
                    rel = (team[i] == local_team) ? 1 : 0;
                }
                EspBoxOut b = { rel, hp[i], wid[i], cx, y1, y2, dist[i], "", 0, {{0}} };
                b.nbones = read_odq_bones(player_objs[i], vp, b.bones, MAX_BONES);
                for (int k = 0; k < n_names; k++) {
                    if (actor_names[k].id0 == owner_id[i] || actor_names[k].id1 == owner_id[i]) {
                        snprintf(b.name, sizeof b.name, "%s", actor_names[k].name);
                        break;
                    }
                }
                out_owner[nout] = (int)owner_id[i];
                out[nout++] = b;
            }

            const char *aim_reason = NULL;
            int have_aim = aim_select(out, nout, vp, cam_pos, NULL, NULL, NULL, out_owner, &aim_st, &aim_reason);
            float dt_s = (float)(now - last_step_t);
            last_step_t = now;
            if (aim_st.enabled && last_fg == 1) {
                hm_set_target(&hm, have_aim);
                float ox = 0.f, oy = 0.f;
                if (hm_step(&hm, aim_st.target.dx_ndc, aim_st.target.dy_ndc, 90.0f, dt_s, &ox, &oy)) {
                    uinput_aim_move_ndc(ox, oy);
                    last_move_t = now;
                } else if (now - last_move_t > 0.12) {
                    uinput_aim_release();
                }
            } else {
                hm_set_target(&hm, 0);
                uinput_aim_release();
            }
            sort_boxes(out, nout);
            for (int i = 0; i < nout; i++) {
                printf("B %d %.4f %.4f %.4f %d %d %s\n",
                       out[i].rel, out[i].cx, out[i].y1, out[i].y2,
                       out[i].hp, out[i].wid, out[i].name);
                if (out[i].nbones > 0) {
                    printf("K %d", i);
                    for (int k = 0; k < out[i].nbones; k++) {
                        printf(" %d:%.4f,%.4f", out[i].bones[k].key, out[i].bones[k].nx, out[i].bones[k].ny);
                    }
                    printf("\n");
                }
            }
            aim_emit(&aim_st);
            printf("N %d\n", nout);
        } else {
            hm_set_target(&hm, 0);
            uinput_aim_release();
            last_step_t = now;
            chams_begin_frame(NULL);
            chams_end_frame();
            printf("N 0\n");
        }

        fflush(stdout);
        if (ferror(stdout)) break;
        double rem = (double)frame_ns * 1e-9 - (mono_now() - now);
        if (rem > 0.0005) {
            long rem_ns = (long)(rem * 1e9);
            if (rem_ns > frame_ns) rem_ns = frame_ns;
            struct timespec t = { 0, rem_ns };
            nanosleep(&t, NULL);
        }
    }
    uinput_aim_close();
    return 0;
}
