#ifndef GAMEPAD_MODEL_H
#define GAMEPAD_MODEL_H
#include <stdbool.h>
#include <stdint.h>

/* Stable controller layout and multitouch state, independent of Wayland/uinput. */
enum control_id {
    C_HIDE, C_EXIT, C_LB, C_LT, C_RB, C_RT, C_BACK, C_GUIDE, C_START,
    C_LS, C_DPAD, C_RS, C_L3, C_R3, C_A, C_B, C_X, C_Y, C_COUNT
};
enum button_id {
    B_A, B_B, B_X, B_Y, B_LB, B_RB, B_BACK, B_START, B_GUIDE, B_L3, B_R3, B_COUNT
};
enum axis_id { AX_LX, AX_LY, AX_RX, AX_RY, AX_LT, AX_RT, AX_HX, AX_HY, AX_COUNT };
struct control { double x, y, w, h; bool circle; const char *label; };
struct finger { bool active; int32_t id; enum control_id control; double x, y; };
struct pad_state { bool buttons[B_COUNT]; int axes[AX_COUNT]; };
struct pad {
    int width, height;
    bool hidden, exit_enabled, exit_holding;
    int32_t exit_id;
    uint64_t exit_started_ms;
    struct control controls[C_COUNT];
    struct finger fingers[32];
};
void pad_layout(struct pad *p, int w, int h);
#define PAD_EXIT_HOLD_MS 3000u
#define PAD_EXIT_STATUS 42
bool pad_down(struct pad *p, int32_t id, double x, double y, uint64_t now_ms);
void pad_motion(struct pad *p, int32_t id, double x, double y);
void pad_up(struct pad *p, int32_t id);
void pad_cancel(struct pad *p);
bool pad_visible(const struct pad *p, enum control_id id);
bool pad_active(const struct pad *p, enum control_id id);
uint64_t pad_exit_elapsed(const struct pad *p, uint64_t now_ms);
void pad_get_state(const struct pad *p, struct pad_state *state);
#endif
