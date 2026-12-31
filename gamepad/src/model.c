#include "model.h"
#include <math.h>
#include <string.h>

static void put(struct pad *p, enum control_id id, double x, double y,
                double w, double h, bool circle, const char *label, double s) {
    p->controls[id] = (struct control){x, y, w*s, h*s, circle, label};
}
void pad_layout(struct pad *p, int w, int h) {
    p->width = w; p->height = h;
    double s = fmin(w / 1280.0, h / 720.0);
    double mid = w / 2.0;
#define P(id,x,y,bw,bh,c,txt) put(p,id,x,y,bw,bh,c,txt,s)
    P(C_HIDE,mid,30*s,128,44,false,"HIDE");
    P(C_EXIT,mid+158*s,30*s,156,44,false,"HOLD EXIT");
    P(C_LB,70*s,55*s,112,50,false,"LB");
    P(C_LT,190*s,55*s,112,50,false,"LT");
    P(C_RT,w-190*s,55*s,112,50,false,"RT");
    P(C_RB,w-70*s,55*s,112,50,false,"RB");
    P(C_LS,140*s,h-300*s,156,156,true,"L");
    P(C_DPAD,140*s,h-110*s,152,152,true,"+");
    P(C_L3,260*s,h-300*s,58,58,true,"L3");
    P(C_RS,w-140*s,h-110*s,156,156,true,"R");
    P(C_R3,w-260*s,h-110*s,58,58,true,"R3");
    P(C_Y,w-140*s,h-353*s,58,58,true,"Y");
    P(C_B,w-87*s,h-300*s,58,58,true,"B");
    P(C_A,w-140*s,h-247*s,58,58,true,"A");
    P(C_X,w-193*s,h-300*s,58,58,true,"X");
    P(C_BACK,mid-92*s,h-42*s,112,48,false,"SELECT");
    P(C_GUIDE,mid,h-42*s,50,50,true,"HOME");
    P(C_START,mid+92*s,h-42*s,112,48,false,"START");
#undef P
    pad_cancel(p);
}
bool pad_visible(const struct pad *p, enum control_id id) {
    if(id==C_EXIT) return p->exit_enabled && !p->hidden;
    return id==C_HIDE || !p->hidden;
}
static bool hit(const struct control *c, double x, double y) {
    double dx = (x-c->x)/(c->w/2), dy = (y-c->y)/(c->h/2);
    return c->circle ? dx*dx+dy*dy <= 1.0 : fabs(dx)<=1.0 && fabs(dy)<=1.0;
}
static struct finger *find(struct pad *p, int32_t id) {
    for (unsigned i=0;i<sizeof p->fingers/sizeof p->fingers[0];i++)
        if (p->fingers[i].active && p->fingers[i].id==id) return &p->fingers[i];
    return NULL;
}
bool pad_down(struct pad *p, int32_t id, double x, double y, uint64_t now_ms) {
    pad_up(p,id);
    for (int i=0;i<C_COUNT;i++) {
        if (!pad_visible(p,i) || !hit(&p->controls[i],x,y)) continue;
        if (i==C_HIDE) { p->hidden=!p->hidden; pad_cancel(p); return true; }
        if (i==C_EXIT && p->exit_holding) return true;
        for (unsigned j=0;j<sizeof p->fingers/sizeof p->fingers[0];j++) {
            if (p->fingers[j].active) continue;
            p->fingers[j]=(struct finger){true,id,i,x,y};
            if(i==C_EXIT) { p->exit_holding=true; p->exit_id=id; p->exit_started_ms=now_ms; }
            return true;
        }
        break;
    }
    return false;
}
void pad_motion(struct pad *p, int32_t id, double x, double y) {
    struct finger *f=find(p,id);
    if(f) {
        if(f->control==C_EXIT && !hit(&p->controls[C_EXIT],x,y)) { pad_up(p,id); return; }
        f->x=x; f->y=y;
    }
}
void pad_up(struct pad *p, int32_t id) {
    struct finger *f=find(p,id); if(f) f->active=false;
    if(p->exit_holding && p->exit_id==id) p->exit_holding=false;
}
void pad_cancel(struct pad *p) { memset(p->fingers,0,sizeof p->fingers); p->exit_holding=false; }
uint64_t pad_exit_elapsed(const struct pad *p, uint64_t now_ms) {
    if(!p->exit_holding || !pad_visible(p,C_EXIT) || now_ms<p->exit_started_ms) return 0;
    return now_ms-p->exit_started_ms;
}
bool pad_active(const struct pad *p, enum control_id id) {
    for (unsigned i=0;i<sizeof p->fingers/sizeof p->fingers[0];i++)
        if(p->fingers[i].active && p->fingers[i].control==id) return true;
    return false;
}
static int hat(double v) { return v>0.30 ? 1 : v< -0.30 ? -1 : 0; }
static void stick(const struct control *c, const struct finger *f,int *x,int *y) {
    double dx=(f->x-c->x)/(c->w/2),dy=(f->y-c->y)/(c->h/2);
    double len=hypot(dx,dy);
    if (len<0.09) { *x=*y=0; return; }
    double mag=fmin(1.0,(len-0.09)/0.91);
    *x=(int)lround(32767.0*mag*dx/len); *y=(int)lround(32767.0*mag*dy/len);
}
void pad_get_state(const struct pad *p, struct pad_state *s) {
    memset(s,0,sizeof *s);
    if (p->hidden) return;
    static const enum control_id btn[B_COUNT]={C_A,C_B,C_X,C_Y,C_LB,C_RB,C_BACK,C_START,C_GUIDE,C_L3,C_R3};
    for (int i=0;i<B_COUNT;i++) s->buttons[i]=pad_active(p,btn[i]);
    s->axes[AX_LT]=pad_active(p,C_LT)?255:0; s->axes[AX_RT]=pad_active(p,C_RT)?255:0;
    bool left=false,right=false,dpad=false;
    for (unsigned i=0;i<sizeof p->fingers/sizeof p->fingers[0];i++) {
        const struct finger *f=&p->fingers[i]; if(!f->active) continue;
        const struct control *c=&p->controls[f->control];
        if (f->control==C_LS && !left) { stick(c,f,&s->axes[AX_LX],&s->axes[AX_LY]); left=true; }
        if (f->control==C_RS && !right) { stick(c,f,&s->axes[AX_RX],&s->axes[AX_RY]); right=true; }
        if (f->control==C_DPAD && !dpad) { s->axes[AX_HX]=hat((f->x-c->x)/(c->w/2)); s->axes[AX_HY]=hat((f->y-c->y)/(c->h/2)); dpad=true; }
    }
}
