#include "model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void press(struct pad *p, enum control_id c, int id) { assert(pad_down(p,id,p->controls[c].x,p->controls[c].y,1000)); }
int main(void) {
    struct pad p={0}; struct pad_state s,zero={0}; pad_layout(&p,1280,720);
    assert(!pad_down(&p,77,640,360,1000));
    press(&p,C_A,1); press(&p,C_X,2); press(&p,C_LT,3); press(&p,C_A,4);
    pad_get_state(&p,&s); assert(s.buttons[B_A] && s.buttons[B_X] && s.axes[AX_LT]==255);
    pad_up(&p,1); pad_get_state(&p,&s); assert(s.buttons[B_A]);
    pad_up(&p,4); pad_get_state(&p,&s); assert(!s.buttons[B_A] && s.buttons[B_X]);
    press(&p,C_LS,5); pad_motion(&p,5,p.controls[C_LS].x+1000,p.controls[C_LS].y);
    press(&p,C_RS,6); pad_motion(&p,6,p.controls[C_RS].x,p.controls[C_RS].y-1000);
    press(&p,C_DPAD,7); pad_motion(&p,7,p.controls[C_DPAD].x-50,p.controls[C_DPAD].y+50);
    pad_get_state(&p,&s); assert(s.axes[AX_LX]==32767 && s.axes[AX_RY]==-32767 && s.axes[AX_HX]==-1 && s.axes[AX_HY]==1);
    press(&p,C_HIDE,8); pad_get_state(&p,&s); assert(p.hidden && !memcmp(&s,&zero,sizeof s));
    assert(!pad_down(&p,9,p.controls[C_A].x,p.controls[C_A].y,1000));
    press(&p,C_HIDE,10); assert(!p.hidden); press(&p,C_B,11); pad_cancel(&p); pad_get_state(&p,&s); assert(!memcmp(&s,&zero,sizeof s));
    press(&p,C_Y,12); pad_layout(&p,2246,1080); pad_get_state(&p,&s); assert(!memcmp(&s,&zero,sizeof s));
    assert(!pad_visible(&p,C_EXIT)); p.exit_enabled=true; assert(pad_visible(&p,C_EXIT));
    press(&p,C_EXIT,20); assert(p.exit_holding && pad_exit_elapsed(&p,3999)==2999);
    assert(pad_exit_elapsed(&p,4000)==PAD_EXIT_HOLD_MS);
    pad_get_state(&p,&s); assert(!memcmp(&s,&zero,sizeof s));
    press(&p,C_EXIT,21); pad_up(&p,20); assert(!p.exit_holding && !pad_exit_elapsed(&p,5000));
    press(&p,C_EXIT,22); pad_motion(&p,22,p.controls[C_EXIT].x+1000,p.controls[C_EXIT].y);
    assert(!p.exit_holding); pad_motion(&p,22,p.controls[C_EXIT].x,p.controls[C_EXIT].y); assert(!p.exit_holding);
    press(&p,C_EXIT,23); pad_cancel(&p); assert(!p.exit_holding);
    press(&p,C_EXIT,24); press(&p,C_HIDE,25); assert(p.hidden && !p.exit_holding && !pad_visible(&p,C_EXIT));
    press(&p,C_HIDE,26); press(&p,C_EXIT,27); pad_layout(&p,1280,720); assert(!p.exit_holding);
    puts("multitouch, analog axes, dpad, trigger, hide/cancel, resize and exit hold: OK");
    return 0;
}
