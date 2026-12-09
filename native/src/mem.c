#define _GNU_SOURCE
#include "mem.h"
#include "offsets.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

MemRegion g_regs[MAX_REGS];
int g_nregs = 0;
int g_pid = 0;
uint64_t g_base = 0;

double mono_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int pid_alive(int pid) {
    char path[32];
    snprintf(path, sizeof path, "/proc/%d", pid);
    return access(path, F_OK) == 0;
}

int is_pid_foreground(int pid, int *out_adj) {
    char path[64], buf[32];
    snprintf(path, sizeof path, "/proc/%d/oom_score_adj", pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    int adj = atoi(buf);
    if (out_adj) *out_adj = adj;
    return adj <= 50;
}

static int find_pid(const char *pkg) {
    DIR *d = opendir("/proc");
    if (!d) return 0;
    struct dirent *de;
    int pid = 0;
    while ((de = readdir(d))) {
        if (de->d_name[0] < '1' || de->d_name[0] > '9') continue;
        char path[64], buf[128];
        snprintf(path, sizeof path, "/proc/%s/cmdline", de->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = 0;
        if (!strcmp(buf, pkg)) {
            pid = atoi(de->d_name);
            break;
        }
    }
    closedir(d);
    return pid;
}

int rdmem(uint64_t addr, void *buf, size_t size) {
    if (g_pid <= 0 || !addr) return 0;
    struct iovec local = { buf, size };
    struct iovec remote = { (void *)(uintptr_t)addr, size };
    return process_vm_readv(g_pid, &local, 1, &remote, 1, 0) == (ssize_t)size;
}

uint64_t rd64(uint64_t addr) { uint64_t v = 0; return rdmem(addr, &v, 8) ? v : 0; }
uint32_t rd32(uint64_t addr) { uint32_t v = 0; return rdmem(addr, &v, 4) ? v : 0; }
uint16_t rd16(uint64_t addr) { uint16_t v = 0; return rdmem(addr, &v, 2) ? v : 0; }
uint8_t  rd8(uint64_t addr)  { uint8_t  v = 0; return rdmem(addr, &v, 1) ? v : 0; }

int mapped(uint64_t addr) {
    for (int i = 0; i < g_nregs; i++) {
        if (addr >= g_regs[i].s && addr < g_regs[i].e) return 1;
    }
    return 0;
}

int heap_ptr(uint64_t ptr) {
    return ptr >= 0x100000000ULL && ptr < 0x8000000000ULL && !(ptr & 7);
}

int load_maps(void) {
    char path[64];
    snprintf(path, sizeof path, "/proc/%d/maps", g_pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;

    g_nregs = 0;
    g_base = 0;
    char line[512];
    uint64_t bases[8] = {0}, spans[8] = {0};
    int nb = 0;

    while (fgets(line, sizeof line, f) && g_nregs < MAX_REGS) {
        unsigned long long s, e, off;
        char perms[8] = {0}, name[256] = {0};
        int got = sscanf(line, "%llx-%llx %7s %llx %*s %*s %255[^\n]", &s, &e, perms, &off, name);
        if (got < 4) continue;
        char *nm = name;
        while (*nm == ' ') nm++;
        if (strstr(nm, "libunity.so")) {
            if (off == 0 && nb < 8) bases[nb++] = s;
            for (int i = 0; i < nb; i++) if (s >= bases[i]) spans[i] = e;
        }
        if (perms[0] != 'r') continue;
        if (strstr(nm, "/dev/") || strstr(nm, "[vvar") || strstr(nm, "[vsyscall")) continue;
        if (strstr(nm, "dalvik") || strstr(nm, "partition_alloc")) continue;
        if (nm[0] && !strstr(nm, "libunity.so") && nm[0] != '[') continue;
        g_regs[g_nregs].s = s;
        g_regs[g_nregs].e = e;
        g_regs[g_nregs].rw = (perms[1] == 'w');
        g_nregs++;
    }
    fclose(f);

    uint64_t best = 0;
    for (int i = 0; i < nb; i++) {
        uint64_t probe = 0;
        if (!rdmem(bases[i] + TYPE_TABLE_RVA, &probe, 8) || !probe) continue;
        if (spans[i] - bases[i] > best) {
            best = spans[i] - bases[i];
            g_base = bases[i];
        }
    }
    return g_base != 0;
}

int attach_game(const char *pkg) {
    g_pid = 0;
    g_base = 0;
    g_nregs = 0;
    while (!(g_pid = find_pid(pkg))) {
        printf("S waiting for game\n");
        if (ferror(stdout)) return 0;
        struct timespec t = { 1, 0 };
        nanosleep(&t, NULL);
    }
    while (!load_maps()) {
        if (!pid_alive(g_pid)) return attach_game(pkg);
        printf("S libunity.so not mapped\n");
        if (ferror(stdout)) return 0;
        struct timespec t = { 1, 0 };
        nanosleep(&t, NULL);
    }
    printf("S attached pid=%d base=0x%llx\n", g_pid, (unsigned long long)g_base);
    return 1;
}

void resolve_klasses(const int *tidxs, uint64_t *klasses, int count) {
    uint64_t tags[8] = {0};
    int need = 0;
    for (int k = 0; k < count; k++) {
        if (klasses[k]) continue;
        uint64_t tp = rd64(g_base + TYPE_TABLE_RVA + 8ULL * (uint64_t)tidxs[k]);
        if (mapped(tp)) {
            tags[k] = rd64(tp + 8);
            if (tags[k]) need = 1;
        }
    }
    if (!need) return;

    const size_t CH = 4u << 20;
    unsigned char *buf = malloc(CH);
    if (!buf) return;

    for (int i = 0; i < g_nregs && need; i++) {
        if (!g_regs[i].rw) continue;
        uint64_t len = g_regs[i].e - g_regs[i].s;
        if (len > (256ull << 20)) len = 256ull << 20;
        for (uint64_t off = 0; off + 8 <= len && need; off += CH - 8) {
            size_t want = CH;
            if (off + want > len) want = len - off;
            if (!rdmem(g_regs[i].s + off, buf, want)) break;
            for (size_t p = 0; p + 8 <= want; p += 8) {
                uint64_t v = *(uint64_t *)(buf + p);
                for (int k = 0; k < count; k++) {
                    if (klasses[k] || !tags[k] || v != tags[k]) continue;
                    uint64_t cand = g_regs[i].s + off + p - OFF_CLASS_BYVAL;
                    if (cand >= g_regs[i].s && rd64(cand + OFF_CLASS_ELEM) == cand) {
                        klasses[k] = cand;
                        need = 0;
                        for (int j = 0; j < count; j++) {
                            if (!klasses[j] && tags[j]) need = 1;
                        }
                    }
                }
            }
            if (want < CH) break;
        }
    }
    free(buf);
}

void read_il2cpp_str(uint64_t str_ptr, char *out, int max_out) {
    out[0] = '\0';
    if (!heap_ptr(str_ptr) || max_out < 2) return;
    int32_t len = (int32_t)rd32(str_ptr + 0x10);
    if (len <= 0 || len > 64) return;
    uint16_t utf16[64];
    if (!rdmem(str_ptr + 0x14, utf16, (size_t)len * 2)) return;

    int pos = 0;
    for (int i = 0; i < len && pos < max_out - 4; i++) {
        uint16_t c = utf16[i];
        if (c == '\n' || c == '\r') continue;
        if (c < 0x80) {
            out[pos++] = (char)c;
        } else if (c < 0x800) {
            out[pos++] = (char)(0xC0 | (c >> 6));
            out[pos++] = (char)(0x80 | (c & 0x3F));
        } else {
            out[pos++] = (char)(0xE0 | (c >> 12));
            out[pos++] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[pos++] = (char)(0x80 | (c & 0x3F));
        }
    }
    out[pos] = '\0';
}
