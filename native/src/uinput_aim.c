#include "uinput_aim.h"

#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define UINPUT_MAX_ABS   32767
#define ANCHOR_X         23500
#define ANCHOR_Y         18000
#define MIN_SAFE_ABS     3500
#define MAX_SAFE_ABS     29500
#define NDC_TO_TOUCH     6800.0f

static int g_ufd = -1;
static int g_touch_down = 0;
static float g_cur_x = (float)ANCHOR_X;
static float g_cur_y = (float)ANCHOR_Y;

static void emit(int type, int code, int val) {
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = (uint16_t)type;
    ev.code = (uint16_t)code;
    ev.value = val;
    (void)write(g_ufd, &ev, sizeof(ev));
}

int uinput_aim_init(void) {
    if (g_ufd >= 0) return 1;
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) fd = open("/dev/input/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) return 0;

    ioctl(fd, UI_SET_EVBIT, EV_ABS);
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);

    ioctl(fd, UI_SET_ABSBIT, ABS_MT_SLOT);
    ioctl(fd, UI_SET_ABSBIT, ABS_MT_TRACKING_ID);
    ioctl(fd, UI_SET_ABSBIT, ABS_MT_POSITION_X);
    ioctl(fd, UI_SET_ABSBIT, ABS_MT_POSITION_Y);

    struct uinput_abs_setup abs;
    memset(&abs, 0, sizeof(abs));
    abs.absinfo.minimum = 0;
    abs.absinfo.maximum = 9;
    abs.code = ABS_MT_SLOT;
    ioctl(fd, UI_ABS_SETUP, &abs);

    abs.absinfo.minimum = 0;
    abs.absinfo.maximum = 65535;
    abs.code = ABS_MT_TRACKING_ID;
    ioctl(fd, UI_ABS_SETUP, &abs);

    abs.absinfo.minimum = 0;
    abs.absinfo.maximum = UINPUT_MAX_ABS;
    abs.code = ABS_MT_POSITION_X;
    ioctl(fd, UI_ABS_SETUP, &abs);

    abs.code = ABS_MT_POSITION_Y;
    ioctl(fd, UI_ABS_SETUP, &abs);

    struct uinput_setup us;
    memset(&us, 0, sizeof(us));
    us.id.bustype = BUS_VIRTUAL;
    us.id.vendor = 0x18d1;
    us.id.product = 0x4ee7;
    us.id.version = 1;
    snprintf(us.name, UINPUT_MAX_NAME_SIZE, "supremacy-touch");

    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        close(fd);
        return 0;
    }
    g_ufd = fd;
    g_touch_down = 0;
    return 1;
}

void uinput_aim_release(void) {
    if (g_ufd < 0 || !g_touch_down) return;
    emit(EV_ABS, ABS_MT_SLOT, 0);
    emit(EV_ABS, ABS_MT_TRACKING_ID, -1);
    emit(EV_KEY, BTN_TOUCH, 0);
    emit(EV_SYN, SYN_REPORT, 0);
    g_touch_down = 0;
    g_cur_x = (float)ANCHOR_X;
    g_cur_y = (float)ANCHOR_Y;
}

void uinput_aim_move_ndc(float ox_ndc, float oy_ndc) {
    if (g_ufd < 0 && !uinput_aim_init()) return;

    float dx = ox_ndc * NDC_TO_TOUCH;
    float dy = -oy_ndc * NDC_TO_TOUCH;

    if (g_touch_down) {
        float nx = g_cur_x + dx;
        float ny = g_cur_y + dy;
        if (nx < MIN_SAFE_ABS || nx > MAX_SAFE_ABS || ny < MIN_SAFE_ABS || ny > MAX_SAFE_ABS) {
            uinput_aim_release();
        }
    }

    if (!g_touch_down) {
        g_cur_x = (float)ANCHOR_X;
        g_cur_y = (float)ANCHOR_Y;
        emit(EV_ABS, ABS_MT_SLOT, 0);
        emit(EV_ABS, ABS_MT_TRACKING_ID, 100);
        emit(EV_ABS, ABS_MT_POSITION_X, (int)g_cur_x);
        emit(EV_ABS, ABS_MT_POSITION_Y, (int)g_cur_y);
        emit(EV_KEY, BTN_TOUCH, 1);
        emit(EV_SYN, SYN_REPORT, 0);
        g_touch_down = 1;
    }

    g_cur_x += dx;
    g_cur_y += dy;
    emit(EV_ABS, ABS_MT_SLOT, 0);
    emit(EV_ABS, ABS_MT_POSITION_X, (int)g_cur_x);
    emit(EV_ABS, ABS_MT_POSITION_Y, (int)g_cur_y);
    emit(EV_SYN, SYN_REPORT, 0);
}

void uinput_aim_close(void) {
    if (g_ufd >= 0) {
        uinput_aim_release();
        ioctl(g_ufd, UI_DEV_DESTROY);
        close(g_ufd);
        g_ufd = -1;
    }
}
