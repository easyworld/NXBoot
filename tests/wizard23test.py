"""Run the wizard's real navigation callbacks with a headless menu."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

gui = Path("hw/gui")
launcher = (gui / "launcher.c").read_text(encoding="utf8")
pages = (gui / "pages23.h").read_text(encoding="utf8")


def section(code, begin, end):
    start = code.index(begin)
    return code[start:code.index(end, start)]


stubs = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int lv_obj_t, lv_res_t, FILINFO;
typedef void (*screen)(void);
enum { LV_RES_INV, FR_OK };
static int setup_wifi23,expert11,component9,settings_error23;
static int home,writes,network,updates,other,focus;
static lv_obj_t menu[11],*actions[5];
static struct prefs {int magic;} prefs23;
static screen back;
static void welcome23(void);
static void advanced11(void);
static void gui_show(screen fn){fn();}
static void gui_set_back(screen fn){back=fn;}
static void gui_launcher(void){home++;}
static void return_prefs23(void);
static void preferences_page23(void){gui_set_back(return_prefs23);}
void wifi_back11(void);
static void connect_only23(int force){setup_wifi23=force?2:1;gui_set_back(wifi_back11);}
static lv_res_t basic11(lv_obj_t*b){component9=4;gui_set_back(wifi_back11);return LV_RES_INV;}
static void gui_network13(void){network++;}
static void gui_updates(void){updates++;}
static void gui_sources14(void){other++;}
static void component_page9(void){other++;}
static int persist23(struct prefs p){writes++;return 1;}
#define read_versions() ((void)0)
#define page8(title,home) (gui_set_back(gui_launcher),menu)
#define tool23(w,col,row,...) ((w) + (col) + (row)*2)
#define row11(w,x,y,...) ((w) + ((x)>600) + 2*((y)>300))
#define lv_group_focus_obj(p) (focus=(int)((p)-menu))
#define network_info13(...) 1
#define f_stat(...) FR_OK
#define s_printf(...) ((void)0)
#define format11(...) ((void)0)
#define heading8(...) ((void)0)
#define footer8(...) ((void)0)
#define both9(...) ((void)0)
#define hos_line15(...) ((void)0)
#define txt8(...) ((void)0)
"""
body = "".join([
    section(launcher, "static enum { SETUP_NONE23", "int setup_wifi23;"),
    section(launcher, "static lv_res_t welcome_open23(", "static lv_res_t diagnose23("),
    section(launcher, "void wifi_back11(", "unsigned installed11("),
    section(launcher, "static void advanced11(void){", "static lv_res_t emu11("),
    section(pages, "static void return_prefs23(", "static void write_option23("),
    section(pages, "static void finish_setup23(", "static lv_res_t full_restore23("),
])
checks = r"""
int main(void){
    for(int route=0;route<4;route++){
        welcome_open23(NULL);
        if(route<3){wizard_action23(actions[route]);back();}
        assert(setup_run23==SETUP_MANUAL23 && back==advanced11);
        back();
        assert(!setup_run23 && !setup_wifi23 && !home && !writes && focus==8);
        assert(back==gui_launcher);
        return_prefs23();
        assert(focus==0 && back==gui_launcher);
    }
    setup_wifi23=2;wifi_back11();assert(network==1 && !setup_wifi23);
    component9=2;expert11=1;wifi_back11();assert(updates==1 && !other);
    setup_run23=SETUP_FIRST23;welcome23();return_prefs23();
    assert(back==finish_setup23);back();
    assert(home==1 && writes==1 && !setup_run23);
    prefs23.magic=1;welcome_open23(NULL);wizard_action23(actions[3]);
    assert(home==2 && writes==1 && !setup_run23);
    return 0;
}
"""
with TemporaryDirectory() as tmp:
    src = Path(tmp) / "wizard.c"
    exe = src.with_suffix("")
    src.write_text(stubs + body + checks, encoding="utf8")
    run(["gcc", "-std=gnu11", "-O2", "-Werror", "-fsanitize=undefined",
         "-fno-sanitize-recover=all", str(src), "-o", str(exe)], check=True)
    run([exe], check=True)
    print("PASS wizard: manual back, focus, nested screens, first run, finish and unrelated menus")
