#ifndef SUPREMACY_UINPUT_AIM_H
#define SUPREMACY_UINPUT_AIM_H

int uinput_aim_init(void);
void uinput_aim_move_ndc(float ox_ndc, float oy_ndc);
void uinput_aim_release(void);
void uinput_aim_close(void);

#endif
