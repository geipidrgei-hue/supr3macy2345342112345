#ifndef SUPREMACY_CHAMS_H
#define SUPREMACY_CHAMS_H

#include <stdint.h>

int chams_connect(const char *abs_name);
void chams_close(void);
int chams_connected(void);

void chams_begin_frame(const float *vp);
void chams_set_vp(const float *vp);
void chams_add_player(uint64_t odq, int rel);
void chams_end_frame(void);
void chams_reset_caches(void);

#endif
