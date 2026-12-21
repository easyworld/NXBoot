"""Simulate a continuous touch across a countdown / home page change."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

gui = Path("hw/gui")
source = (gui / "gui_main.c").read_text()
pages = (gui / "pages23.h").read_text()
handlers = source[source.index("static bool cancel_press23"):source.index("/* The driver brings a Joy-Con")]
cancel = pages[pages.index("int launch_input23("):pages.index("void launch_tick23(")]
harness = r"""
#include <assert.h>
#include <stdbool.h>
#define LV_INDEV_STATE_REL 0
#define LV_INDEV_STATE_PR 1
typedef struct { int x,y; } point_t;
typedef struct { int state; point_t point; } lv_indev_data_t;
typedef struct { int touch,finger,x,y; } sample_t;
static sample_t s_touch;
static struct { int x,y,touch_frames; } s_inj;
static bool s_touch_ok = true,s_input_hold;
static bool (*s_touch_sink)(sample_t *);
static int counting23,notice23,home,screenshots;
static void touch_poll(sample_t *event){(void)event;}
static void gui_screenshot(void){screenshots++;}
static void gui_launcher(void){home++;}
static void gui_show(void (*fn)(void)){fn();}
static void leave_start23(void){notice23=0;}
static void show_updates23(void){}
"""
checks = r"""
int main(void) {
    lv_indev_data_t p={0};
    for(int frames=1;frames<=200;frames++) {
        counting23=1;home=0;
        s_touch=(sample_t){1,1,240,280};
        for(int t=0;t<frames;t++){
            s_touch.x++;
            _touch_read(&p);
            assert(!counting23 && home==1 && !p.state);
        }
        s_touch.finger=2;_touch_read(&p);assert(!p.state && !screenshots);
        s_touch.touch=0;s_touch.finger=1;_touch_read(&p);assert(!p.state);
        s_touch.finger=0;_touch_read(&p);assert(!p.state);
        s_touch=(sample_t){1,1,240,280};_touch_read(&p);
        assert(p.state && p.point.x==240 && p.point.y==280);
        s_touch=(sample_t){0};_touch_read(&p);assert(!p.state);
    }
    counting23=1;home=0;s_inj.touch_frames=10;
    while(s_inj.touch_frames){_touch_read(&p);assert(!p.state);}
    assert(home==1);
    s_inj.touch_frames=2;_touch_read(&p);assert(p.state);_touch_read(&p);assert(!p.state);
    bool masked=false;
    counting23=1;home=0;
    for(int i=0;i<200;i++)assert(cancel_press23(&masked,true));
    assert(home==1 && cancel_press23(&masked,false) && !masked);
    assert(!cancel_press23(&masked,true));
    notice23=1;s_touch=(sample_t){1,1,240,280};_touch_read(&p);
    assert(p.state && !notice23);
    return 0;
}
"""
with TemporaryDirectory() as tmp:
    src = Path(tmp) / "press.c"
    exe = src.with_suffix("")
    src.write_text(harness + cancel + handlers + checks)
    run(["gcc", "-std=gnu11", "-O2", "-Wall", "-Werror", "-fsanitize=undefined",
         "-fno-sanitize-recover=all", str(src), "-o", str(exe)],check=True)
    run([exe],check=True)
    print("PASS countdown, held touch 1..200 samples, release, next tap, injected taps, held keys, background interaction")
