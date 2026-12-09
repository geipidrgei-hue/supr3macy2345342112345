#ifndef SUPREMACY_MEM_H
#define SUPREMACY_MEM_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct {
    uint64_t s;
    uint64_t e;
    int rw;
} MemRegion;

extern MemRegion g_regs[];
extern int g_nregs;
extern int g_pid;
extern uint64_t g_base;

double mono_now(void);
int pid_alive(int pid);
int is_pid_foreground(int pid, int *out_adj);
int attach_game(const char *pkg);
int load_maps(void);

int rdmem(uint64_t addr, void *buf, size_t size);
uint64_t rd64(uint64_t addr);
uint32_t rd32(uint64_t addr);
uint16_t rd16(uint64_t addr);
uint8_t rd8(uint64_t addr);

int mapped(uint64_t addr);
int heap_ptr(uint64_t ptr);

void resolve_klasses(const int *tidxs, uint64_t *klasses, int count);
void read_il2cpp_str(uint64_t str_ptr, char *out, int max_out);

#endif
