#define _GNU_SOURCE
#include "model.h"
#include "wlr-layer-shell-client-protocol.h"
#include <wayland-client.h>
#include <cairo/cairo.h>
#include <libevdev/libevdev.h>
#include <libevdev/libevdev-uinput.h>
#include <linux/input.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define VERSION "0.1.2"
#define PI 3.14159265358979323846
struct app;
struct buffer { struct app *app; struct wl_buffer *wl; void *data; size_t bytes; int width,height,stride; bool busy; };
struct app {
    struct pad pad;
    struct pad_state last;
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_touch *touch;
    struct zwlr_layer_shell_v1 *shell;
    struct zwlr_layer_surface_v1 *layer;
    struct wl_surface *surface;
    struct libevdev_uinput *uinput;
    struct buffer buffers[3];
    uint32_t seat_name;
    unsigned exit_countdown;
    bool running, configured, dirty, region_dirty, preview, failed, exit_requested;
};
static volatile sig_atomic_t stopping;
static void stop(int sig) { (void)sig; stopping=1; }
static void render(struct app *a);
static void fail(struct app *a,const char *what) { fprintf(stderr,"gamescope-gamepad: %s\n",what); a->failed=true; a->running=false; }
static uint64_t monotonic_ms(void) {
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)<0) return 0;
    return (uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static void update_exit(struct app *a) {
    uint64_t elapsed=pad_exit_elapsed(&a->pad,monotonic_ms());
    if(a->pad.exit_holding && elapsed>=PAD_EXIT_HOLD_MS) {
        fprintf(stderr,"gamescope-gamepad: exit session requested\n");
        a->exit_requested=true; a->running=false; return;
    }
    unsigned seconds=a->pad.exit_holding ? (PAD_EXIT_HOLD_MS-elapsed+999)/1000 : 0;
    if(a->exit_countdown!=seconds) { a->exit_countdown=seconds; a->dirty=true; }
}

static const unsigned buttons[B_COUNT]={BTN_SOUTH,BTN_EAST,BTN_WEST,BTN_NORTH,BTN_TL,BTN_TR,BTN_SELECT,BTN_START,BTN_MODE,BTN_THUMBL,BTN_THUMBR};
static const unsigned axes[AX_COUNT]={ABS_X,ABS_Y,ABS_RX,ABS_RY,ABS_Z,ABS_RZ,ABS_HAT0X,ABS_HAT0Y};
static int create_gamepad(struct app *a) {
    struct libevdev *dev=libevdev_new(); if(!dev) return -ENOMEM;
    libevdev_set_name(dev,"Gamescope Touch Gamepad");
    libevdev_set_id_bustype(dev,BUS_VIRTUAL); libevdev_set_id_vendor(dev,0); libevdev_set_id_product(dev,0); libevdev_set_id_version(dev,1);
    int r=0;
    for(int i=0;i<B_COUNT && r>=0;i++) r=libevdev_enable_event_code(dev,EV_KEY,buttons[i],NULL);
    for(int i=0;i<AX_COUNT && r>=0;i++) {
        struct input_absinfo abs={0};
        if(i<=AX_RY) { abs.minimum=-32767; abs.maximum=32767; abs.flat=1024; }
        else if(i<=AX_RT) { abs.minimum=0; abs.maximum=255; }
        else { abs.minimum=-1; abs.maximum=1; }
        r=libevdev_enable_event_code(dev,EV_ABS,axes[i],&abs);
    }
    if(r>=0) r=libevdev_uinput_create_from_device(dev,LIBEVDEV_UINPUT_OPEN_MANAGED,&a->uinput);
    libevdev_free(dev);
    if(r>=0) fprintf(stderr,"gamescope-gamepad: created %s\n",libevdev_uinput_get_devnode(a->uinput));
    return r;
}
static void sync_pad(struct app *a) {
    struct pad_state s; pad_get_state(&a->pad,&s); bool changed=false; int r=0;
    bool visual_change=memcmp(&s,&a->last,sizeof s)!=0;
    if(a->uinput) {
        for(int i=0;i<B_COUNT && r>=0;i++) if(s.buttons[i]!=a->last.buttons[i]) {
            r=libevdev_uinput_write_event(a->uinput,EV_KEY,buttons[i],s.buttons[i]); changed=true;
        }
        for(int i=0;i<AX_COUNT && r>=0;i++) if(s.axes[i]!=a->last.axes[i]) {
            r=libevdev_uinput_write_event(a->uinput,EV_ABS,axes[i],s.axes[i]); changed=true;
        }
        if(changed && r>=0) r=libevdev_uinput_write_event(a->uinput,EV_SYN,SYN_REPORT,0);
        if(r<0) { fail(a,strerror(-r)); return; }
    }
    a->last=s; a->dirty |= visual_change;
}
static void free_buffer(struct buffer *b) {
    if(b->wl) wl_buffer_destroy(b->wl);
    if(b->data) munmap(b->data,b->bytes);
    *b=(struct buffer){0};
}
static void buffer_release(void *data,struct wl_buffer *wl) {
    (void)wl; struct buffer *b=data; struct app *a=b->app;
    /* Gamescope memoizes imported layer-shell textures by buffer identity.
     * A released SHM buffer can still have a cached copy of its old pixels.
     * Retire it instead of repainting and attaching the same wl_buffer. */
    free_buffer(b);
    if(a->dirty) render(a);
}
static const struct wl_buffer_listener buffer_listener={.release=buffer_release};
static struct buffer *get_buffer(struct app *a) {
    const int w=a->pad.width,h=a->pad.height;
    for(int i=0;i<3;i++) {
        struct buffer *b=&a->buffers[i]; if(b->busy) continue;
        free_buffer(b); int stride=cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32,w);
        if(stride<0 || h<1 || (size_t)stride*(size_t)h>INT32_MAX) { fail(a,"invalid buffer size"); return NULL; }
        size_t size=(size_t)stride*h;
        int fd=memfd_create("gamescope-gamepad",MFD_CLOEXEC);
        if(fd<0 || ftruncate(fd,(off_t)size)<0) { if(fd>=0) close(fd); fail(a,"memfd allocation failed"); return NULL; }
        void *mem=mmap(NULL,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        if(mem==MAP_FAILED) { close(fd); fail(a,"buffer mapping failed"); return NULL; }
        struct wl_shm_pool *pool=wl_shm_create_pool(a->shm,fd,(int)size);
        close(fd);
        struct wl_buffer *wl=wl_shm_pool_create_buffer(pool,0,w,h,stride,WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        *b=(struct buffer){a,wl,mem,size,w,h,stride,false};
        wl_buffer_add_listener(wl,&buffer_listener,b);
        return b;
    }
    return NULL;
}
static void shape(cairo_t *cr,const struct control *c) {
    if(c->circle) { cairo_arc(cr,c->x,c->y,c->w/2,0,2*PI); return; }
    double x=c->x-c->w/2,y=c->y-c->h/2,r=c->h*0.28;
    cairo_new_sub_path(cr); cairo_arc(cr,x+c->w-r,y+r,r,-PI/2,0);
    cairo_arc(cr,x+c->w-r,y+c->h-r,r,0,PI/2);
    cairo_arc(cr,x+r,y+c->h-r,r,PI/2,PI);
    cairo_arc(cr,x+r,y+r,r,PI,3*PI/2); cairo_close_path(cr);
}
static void label(cairo_t *cr,double x,double y,double size,const char *s) {
    cairo_set_source_rgba(cr,1,1,1,0.93); cairo_set_font_size(cr,size);
    cairo_text_extents_t e; cairo_text_extents(cr,s,&e);
    cairo_move_to(cr,x-e.width/2-e.x_bearing,y-e.height/2-e.y_bearing); cairo_show_text(cr,s);
}
static void draw_control(struct app *a,cairo_t *cr,enum control_id id,double scale) {
    const struct control *c=&a->pad.controls[id]; bool held=pad_active(&a->pad,id);
    cairo_new_path(cr); shape(cr,c);
    if(id==C_EXIT) cairo_set_source_rgba(cr,held?0.65:0.32,0.09,0.12,held?0.90:0.65);
    else if(held) cairo_set_source_rgba(cr,0.12,0.60,0.88,0.76);
    else cairo_set_source_rgba(cr,0.045,0.06,0.085,0.55);
    cairo_fill_preserve(cr); cairo_set_source_rgba(cr,0.84,0.91,1,held?0.95:0.48);
    cairo_set_line_width(cr,2*scale); cairo_stroke(cr);
    if(id==C_LS || id==C_RS) {
        int ax=(id==C_LS?AX_LX:AX_RX); double dx=a->last.axes[ax]/32767.0,dy=a->last.axes[ax+1]/32767.0;
        double x=c->x+dx*c->w*0.25,y=c->y+dy*c->h*0.25;
        cairo_arc(cr,x,y,c->w*0.24,0,2*PI); cairo_set_source_rgba(cr,0.76,0.85,0.95,0.48); cairo_fill(cr);
        label(cr,x,y,17*scale,c->label);
    } else if(id==C_DPAD) {
        double step=c->w*0.30;
        label(cr,c->x,c->y-step,25*scale,"↑"); label(cr,c->x,c->y+step,25*scale,"↓");
        label(cr,c->x-step,c->y,25*scale,"←"); label(cr,c->x+step,c->y,25*scale,"→");
        cairo_arc(cr,c->x,c->y,4*scale,0,2*PI); cairo_set_source_rgba(cr,1,1,1,0.7); cairo_fill(cr);
    } else {
        const char *s=id==C_HIDE ? (a->pad.hidden?"GAMEPAD":"HIDE") : c->label;
        char countdown[24];
        if(id==C_EXIT && held) {
            unsigned seconds=a->exit_countdown ? a->exit_countdown : 3;
            snprintf(countdown,sizeof countdown,"EXIT %us",seconds); s=countdown;
        }
        double fs=(id==C_GUIDE?11: (id==C_HIDE||id==C_EXIT||id==C_BACK||id==C_START?15:21))*scale;
        label(cr,c->x,c->y,fs,s);
    }
}
/* Limit input to visible controls. The transparent center remains touchable by the game. */
static void update_region(struct app *a) {
    struct wl_region *region=wl_compositor_create_region(a->compositor);
    for(int i=0;i<C_COUNT;i++) {
        if(!pad_visible(&a->pad,i)) continue;
        const struct control *c=&a->pad.controls[i];
        if(!c->circle) {
            int x=(int)floor(c->x-c->w/2),y=(int)floor(c->y-c->h/2);
            wl_region_add(region,x,y,(int)ceil(c->x+c->w/2)-x,(int)ceil(c->y+c->h/2)-y);
        } else {
            int top=(int)floor(c->y-c->h/2),bottom=(int)ceil(c->y+c->h/2);
            for(int y=top;y<bottom;y+=4) {
                int h=bottom-y<4?bottom-y:4; double dy=(y+h*0.5-c->y)/(c->h/2);
                double dx=c->w*0.5*sqrt(fmax(0,1-dy*dy));
                int x=(int)floor(c->x-dx),w=(int)ceil(c->x+dx)-x;
                if(w>0) wl_region_add(region,x,y,w,h);
            }
        }
    }
    wl_surface_set_input_region(a->surface,region); wl_region_destroy(region);
}
static void render(struct app *a) {
    if(!a->running || !a->configured || !a->dirty) return;
    struct buffer *b=get_buffer(a); if(!b) return;
    cairo_surface_t *image=cairo_image_surface_create_for_data(b->data,CAIRO_FORMAT_ARGB32,b->width,b->height,b->stride);
    cairo_t *cr=cairo_create(image); cairo_set_operator(cr,CAIRO_OPERATOR_CLEAR); cairo_paint(cr);
    cairo_set_operator(cr,CAIRO_OPERATOR_OVER); cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
    double s=fmin(b->width/1280.0,b->height/720.0);
    for(int i=0;i<C_COUNT;i++) if(pad_visible(&a->pad,i)) draw_control(a,cr,i,s);
    cairo_destroy(cr); cairo_surface_flush(image); cairo_surface_destroy(image);
    if(a->region_dirty) { update_region(a); a->region_dirty=false; }
    wl_surface_attach(a->surface,b->wl,0,0); wl_surface_damage(a->surface,0,0,b->width,b->height);
    b->busy=true; a->dirty=false; wl_surface_commit(a->surface);
}
static void touch_down(void *data,struct wl_touch *t,uint32_t serial,uint32_t time,struct wl_surface *surface,int32_t id,wl_fixed_t x,wl_fixed_t y) {
    (void)t;(void)serial;(void)time; struct app *a=data;
    bool hidden=a->pad.hidden;
    if(surface==a->surface) pad_down(&a->pad,id,wl_fixed_to_double(x),wl_fixed_to_double(y),monotonic_ms());
    if(hidden!=a->pad.hidden) a->region_dirty=true;
    a->dirty=true;
    /* Send button transitions on each event, even for a tap within one frame. */
    sync_pad(a);
}
static void touch_up(void *data,struct wl_touch *t,uint32_t serial,uint32_t time,int32_t id) {
    (void)t;(void)serial;(void)time; struct app *a=data; pad_up(&a->pad,id); a->dirty=true; sync_pad(a);
}
static void touch_motion(void *data,struct wl_touch *t,uint32_t time,int32_t id,wl_fixed_t x,wl_fixed_t y) {
    (void)t;(void)time; struct app *a=data; bool holding=a->pad.exit_holding;
    pad_motion(&a->pad,id,wl_fixed_to_double(x),wl_fixed_to_double(y)); sync_pad(a);
    if(holding!=a->pad.exit_holding) a->dirty=true;
}
static void touch_frame(void *data,struct wl_touch *t) { (void)t; render(data); }
static void touch_cancel(void *data,struct wl_touch *t) { (void)t; struct app *a=data; pad_cancel(&a->pad); a->dirty=true; sync_pad(a); render(a); }
static const struct wl_touch_listener touch_listener={.down=touch_down,.up=touch_up,.motion=touch_motion,.frame=touch_frame,.cancel=touch_cancel};
static void release_touch(struct app *a) {
    if(!a->touch) return;
    if(wl_touch_get_version(a->touch)>=WL_TOUCH_RELEASE_SINCE_VERSION) wl_touch_release(a->touch); else wl_touch_destroy(a->touch);
    a->touch=NULL; pad_cancel(&a->pad); sync_pad(a);
}
static void seat_caps(void *data,struct wl_seat *seat,uint32_t caps) {
    struct app *a=data;
    if((caps&WL_SEAT_CAPABILITY_TOUCH) && !a->touch) {
        a->touch=wl_seat_get_touch(seat); wl_touch_add_listener(a->touch,&touch_listener,a);
        fprintf(stderr,"gamescope-gamepad: Wayland touch available\n");
    } else if(!(caps&WL_SEAT_CAPABILITY_TOUCH) && a->touch) { release_touch(a); render(a); }
}
static void seat_label(void *d,struct wl_seat *s,const char *name) { (void)d;(void)s;(void)name; }
static const struct wl_seat_listener seat_listener={.capabilities=seat_caps,.name=seat_label};
static void global(void *data,struct wl_registry *registry,uint32_t name,const char *interface,uint32_t v) {
    struct app *a=data;
    if(!strcmp(interface,wl_compositor_interface.name)) a->compositor=wl_registry_bind(registry,name,&wl_compositor_interface,v<4?v:4);
    else if(!strcmp(interface,wl_shm_interface.name)) a->shm=wl_registry_bind(registry,name,&wl_shm_interface,1);
    else if(!strcmp(interface,zwlr_layer_shell_v1_interface.name)) a->shell=wl_registry_bind(registry,name,&zwlr_layer_shell_v1_interface,v<4?v:4);
    else if(!strcmp(interface,wl_seat_interface.name) && !a->seat) {
        a->seat=wl_registry_bind(registry,name,&wl_seat_interface,v<5?v:5); a->seat_name=name; wl_seat_add_listener(a->seat,&seat_listener,a);
    }
}
static void global_remove(void *data,struct wl_registry *registry,uint32_t name) {
    (void)registry; struct app *a=data; if(a->seat_name==name) { release_touch(a); fail(a,"Wayland seat removed"); }
}
static const struct wl_registry_listener registry_listener={.global=global,.global_remove=global_remove};
static void configure(void *data,struct zwlr_layer_surface_v1 *layer,uint32_t serial,uint32_t w,uint32_t h) {
    struct app *a=data; zwlr_layer_surface_v1_ack_configure(layer,serial);
    if(!w || !h || w>8192 || h>8192) { fail(a,"invalid layer-shell size"); return; }
    if(!a->configured || (int)w!=a->pad.width || (int)h!=a->pad.height) {
        pad_layout(&a->pad,(int)w,(int)h); sync_pad(a);
        fprintf(stderr,"gamescope-gamepad: overlay %ux%u\n",w,h);
    }
    a->configured=true; a->dirty=true; a->region_dirty=true; render(a);
}
static void closed(void *data,struct zwlr_layer_surface_v1 *layer) { (void)layer; ((struct app *)data)->running=false; }
static const struct zwlr_layer_surface_v1_listener layer_listener={.configure=configure,.closed=closed};
static void event_loop(struct app *a) {
    int fd=wl_display_get_fd(a->display);
    while(a->running && !stopping) {
        while(wl_display_prepare_read(a->display)!=0) {
            if(wl_display_dispatch_pending(a->display)<0) { fail(a,"Wayland dispatch failed"); return; }
        }
        int f=wl_display_flush(a->display); bool want_write=f<0 && errno==EAGAIN;
        if(f<0 && !want_write) { wl_display_cancel_read(a->display); fail(a,"Wayland flush failed"); return; }
        struct pollfd p={.fd=fd,.events=POLLIN|(want_write?POLLOUT:0)};
        int r=poll(&p,1,250);
        if(r>0 && (p.revents&POLLIN)) {
            if(wl_display_read_events(a->display)<0) { fail(a,"Wayland connection closed"); return; }
        } else wl_display_cancel_read(a->display);
        if(r<0 && errno!=EINTR) { fail(a,"poll failed"); return; }
        if(r>0 && (p.revents&(POLLERR|POLLHUP|POLLNVAL))) { fail(a,"Wayland connection closed"); return; }
        if(wl_display_dispatch_pending(a->display)<0) { fail(a,"Wayland dispatch failed"); return; }
        if(a->running && !stopping) update_exit(a);
        render(a);
    }
}
static void cleanup(struct app *a) {
    pad_cancel(&a->pad); sync_pad(a);
    if(a->uinput) { libevdev_uinput_destroy(a->uinput); a->uinput=NULL; }
    /* Local proxy cleanup remains safe after a server disconnect. */
    if(a->display) {
        release_touch(a);
        if(a->layer) zwlr_layer_surface_v1_destroy(a->layer);
        if(a->surface) wl_surface_destroy(a->surface);
        for(int i=0;i<3;i++) free_buffer(&a->buffers[i]);
        if(a->seat) wl_proxy_destroy((struct wl_proxy *)a->seat);
        if(a->shell) wl_proxy_destroy((struct wl_proxy *)a->shell);
        if(a->shm) wl_shm_destroy(a->shm);
        if(a->compositor) wl_compositor_destroy(a->compositor);
        if(a->registry) wl_registry_destroy(a->registry);
        wl_display_disconnect(a->display);
    }
}
int main(int argc,char **argv) {
    struct app a={.running=true};
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--hidden")) a.pad.hidden=true;
        else if(!strcmp(argv[i],"--preview")) a.preview=true;
        else if(!strcmp(argv[i],"--exit-session")) a.pad.exit_enabled=true;
        else if(!strcmp(argv[i],"--version")) { puts(VERSION); return 0; }
        else if(!strcmp(argv[i],"--help")) { puts("Usage: gamescope-gamepad [--hidden] [--preview] [--exit-session]\n  --hidden        begin with only the GAMEPAD toggle\n  --preview       draw and test touch without creating /dev/uinput device\n  --exit-session  show a hold-to-exit button (exit status 42) for the launcher\nRequires Gamescope Wayland layer-shell and touch passthrough mode 4."); return 0; }
        else { fprintf(stderr,"Unknown option: %s\n",argv[i]); return 2; }
    }
    struct sigaction sa={.sa_handler=stop}; sigemptyset(&sa.sa_mask); sigaction(SIGINT,&sa,NULL); sigaction(SIGTERM,&sa,NULL);
    a.display=wl_display_connect(NULL);
    if(!a.display) { fail(&a,"cannot connect to Wayland display"); goto done; }
    a.registry=wl_display_get_registry(a.display); wl_registry_add_listener(a.registry,&registry_listener,&a);
    if(wl_display_roundtrip(a.display)<0 || !a.compositor || !a.shm || !a.shell || !a.seat) { fail(&a,"requires wl_compositor, wl_shm, wl_seat and zwlr_layer_shell_v1"); goto done; }
    if(!a.preview) {
        int r=create_gamepad(&a);
        if(r<0) { fprintf(stderr,"gamescope-gamepad: /dev/uinput: %s (use --preview to test UI)\n",strerror(-r)); a.failed=true; goto done; }
    }
    a.surface=wl_compositor_create_surface(a.compositor);
    a.layer=zwlr_layer_shell_v1_get_layer_surface(a.shell,a.surface,NULL,ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,"gamescope-gamepad");
    zwlr_layer_surface_v1_add_listener(a.layer,&layer_listener,&a);
    zwlr_layer_surface_v1_set_anchor(a.layer,ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP|ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM|ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT|ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(a.layer,0,0); zwlr_layer_surface_v1_set_exclusive_zone(a.layer,-1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(a.layer,ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    wl_surface_commit(a.surface); event_loop(&a);
done:
    a.running=false; cleanup(&a); return a.failed?1:(a.exit_requested?PAD_EXIT_STATUS:0);
}
