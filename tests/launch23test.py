"""Offline, compiled checks for persistent launch policy and idle notices."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#define zalloc(n) calloc(1,n)
#include <stdbool.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef unsigned UINT;
typedef int FRESULT;
typedef int FIL;
typedef struct { unsigned fsize; } FILINFO;
enum { FR_OK, FR_NO_FILE, FA_WRITE=1, FA_CREATE_NEW=2 };
enum { MEDIA_BAD, MEDIA_SYS, MEDIA_RAW, MEDIA_FILE };
typedef struct {
 char path[56],label[48],id[8]; unsigned media,base,index;
} Target;
static Target targets[3]={{"emuMMC/RAW1","Test","test",MEDIA_RAW,8192,3},
                         {"emuMMC/SD01","Card","file",MEDIA_FILE,0,4}};
static unsigned nt=2,slot[5]={0,1,0,2},pending,choice;
static char picked[5][48]={"","sys","","stock"};
static int recovery,g_sd_ok=1,blocked,short_write,bad_settings23;
static unsigned board=15,lengths[3];
static int fail_rename;
unsigned board13(void){return board;}
static int safe9(const char*s){return *s&&strchr(s,'/')==NULL;}
static int sd_mount(void){return 0;}
static u8 disk[3][512];
static int idx(const char*p){return strstr(p,".new")?1:strstr(p,".old")?2:0;}
static int f_stat(const char*p,FILINFO*info){info->fsize=lengths[idx(p)];return info->fsize?0:1;}
static int f_open(FIL*f,const char*p,int flags){*f=idx(p);assert(!lengths[*f]);return 0;}
static int f_write(FIL*f,void*src,u32 sz,UINT*w){assert(sz<sizeof disk[0]);lengths[*f]=*w=sz-short_write;memcpy(disk[*f],src,*w);return 0;}
static int f_close(FIL*f){return 0;}
static int f_unlink(const char*p){assert(lengths[idx(p)]);lengths[idx(p)]=0;return 0;}
static int f_rename(const char*f,const char*t){
 int a=idx(f),b=idx(t);
 if(fail_rename&&!--fail_rename)return 1;
 assert(!lengths[b]&&lengths[a]);memcpy(disk[b],disk[a],lengths[a]);lengths[b]=lengths[a];lengths[a]=0;return 0;
}
static int read_at(const char*p,int at,void*d,u32 sz){assert(sz<=lengths[idx(p)]);memcpy(d,disk[idx(p)],sz);return 1;}
static struct Why {int help;} why;
static struct Why*reason13(unsigned kind,const Target*t){why.help=blocked;return &why;}
#include "start23.h"
#define HAVE_CPU_WIFI
#define BPMP_MMU_MAINT_CLN_INV_WAY 1
#define WIFI_IMG_ADDR 0
#define WIFI_MBOX_DONE 777
#define WIFI_MBOX_MAGIC 888
#define CPU_MBOX_EXC 555
#define WIFI_OK 0
#define WIFI_NET_REACHED 5
typedef struct {unsigned exc_taken;}cpu_mbox_t;
static cpu_mbox_t cpu;
#define CPU_MBOX_ADDR (&cpu)
static struct {
 unsigned done,magic,component,result,net_step,catlen,retry_count,connect_timeout,join_req,use_saved13,in_magic;
 u8 join_ssid[33],saved_psk13[32],catalog[32];
} box;
#define W (&box)
typedef int wlanfw_t;
typedef int rtc_time_t;
typedef struct {char ssid[33];u8 psk[32];} network13_t;
static int s_chip_up,s_running,s_fw_ok,disabled13,s_fw,launches,stops,available=1,valid,cache;
static unsigned ms;
static const char*cpu_wifi_bin;static unsigned cpu_wifi_bin_size;
static int rtc13(rtc_time_t*t){return 1;}
static unsigned get_tmr_ms(void){return ms;}
static void wifi_chip_stop(void){stops++;}
static void gui_clock_fast(bool active){}
static void crypto_wipe(void*p,unsigned n){memset(p,0,n);}
static void bpmp_mmu_maintenance(int op,bool flag){}
static void read_prefs14(void){}
static int profile13(network13_t*n){memset(n,0,sizeof *n);return available;}
int cache_only23(wlanfw_t*w){return 1;}
static int stage_radio23(unsigned c,const char **failure){*failure=NULL;W->component=c;return 1;}
static int transfer14(int n){return 1;}
static int seed_radio23(void){return 1;}
static void log_silence(bool flag){}
static void get_tls_time(rtc_time_t*t){}
static void load_hint16(network13_t*n){}
static int cache10(const u8*b,unsigned n){cache++;return valid;}
static const char*wifi_cpu0_launch(const void*a,unsigned n,unsigned e){launches++;return NULL;}
#include "notice23.h"
static void start_check(void){
 assert(!notice_poll23());assert(W->component==2&&W->retry_count==0&&W->use_saved13);
 ms+=200;
}
int main(void){
 unsigned ix=99;
 assert(!preferences23());
 Prefs23 p={.fixed=destination23(2,0),.seconds=5};
 assert(persist23(p)&&preferences23()==1);
 assert(resolve23(preferred23(),&ix)&&!ix);
 Target temp=targets[0];targets[0]=targets[1];targets[1]=temp;
 assert(resolve23(preferred23(),&ix)&&ix==1);
 targets[1].base++;assert(!resolve23(preferred23(),&ix));targets[1]=temp;
 targets[1].index++;assert(!resolve23(preferred23(),&ix));targets[1]=temp;
 targets[1].id[0]='X';assert(!resolve23(preferred23(),&ix));targets[1]=temp;
 nt=1;assert(!resolve23(preferred23(),&ix));nt=2;
 blocked=1;assert(!resolve23(preferred23(),&ix));blocked=0;
 recovery=1;assert(!resolve23(preferred23(),&ix));recovery=0;
 p.fixed=destination23(3,0);assert(persist23(p));slot[3]++;
 assert(!resolve23(preferred23(),&ix));slot[3]--;
 p.remember=1;assert(persist23(p)&&!resolve23(preferred23(),&ix));
 pending=2;choice=0;remember_target23();
 assert(preferences23()==1&&resolve23(preferred23(),&ix)&&!ix);
 assert(!strcmp(preferred23()->path,"emuMMC/SD01"));
 pending=4;remember_target23();assert(preferred23()->kind==2);
 board++;assert(preferences23()==-1&&!prefs23.seconds);board--;
 disk[0][33]^=4;assert(preferences23()==-1&&!prefs23.seconds&&!persist23(p));
 disk[0][33]^=4;assert(preferences23()==1);
 p.seconds=2;assert(!persist23(p));p.seconds=3;short_write=1;
 assert(!persist23(p)&&preferences23()==1&&prefs23.seconds==5);
 short_write=0;
 for(int i=1;i<=2;i++){
  fail_rename=i;assert(!persist23(p)&&preferences23()==-1);
  assert(prefs23.seconds==5&&persist23(prefs23));
 }
 assert(f_rename(START_PATH23,START_OLD23)==0);
 assert(preferences23()==-1&&prefs23.seconds==5&&preferences23()==1);
 puts("PASS startup: reorder, RAW base, file path, missing, incompatible, recovery, stock, slot, last, wrong board, torn settings");
 assert(!due23(100,0,0)&&!due23(0,0,1));
 assert(!due23(86499,100,1)&&due23(86500,100,1));
 assert(!due23(604899,100,7)&&due23(604900,100,7));
 disabled13=1;assert(notice_poll23()==-1&&!launches);disabled13=0;
 available=0;assert(notice_poll23()==-1&&!launches);available=1;
 start_check();notice_stop23();notice_stop23();assert(stops==1&&!cache&&!W->in_magic);
 start_check();ms+=18000;assert(notice_poll23()==-1&&!cache);notice_stop23();
 start_check();cpu.exc_taken=CPU_MBOX_EXC;assert(notice_poll23()==-1&&!cache);notice_stop23();cpu.exc_taken=0;
 start_check();W->done=WIFI_MBOX_DONE;assert(notice_poll23()==-1&&!cache);notice_stop23();
 for(int i=0;i<2;i++){
  valid=i; start_check();W->done=WIFI_MBOX_DONE;W->magic=WIFI_MBOX_MAGIC;
  W->catlen=8;W->net_step=WIFI_NET_REACHED;assert(notice_poll23()==(i?1:-1));
  notice_stop23();assert(cache==i+1);
 }
 assert(stops==launches);
 puts("PASS notices: daily/weekly limits, opt-out, no profile, cancellation, timeout, CPU fault, invalid data, rejected/accepted cache");
}
"""

if __name__ == '__main__':
    gui = Path("hw/gui").resolve()
    utils = (gui.parent / 'third_party/hekate/bdk/utils/util.c').read_text()
    crc = utils[utils.index('u32 crc32_calc'):utils.index('int qsort_compare_int')]
    with TemporaryDirectory() as tmp:
        path = Path(tmp) / 'policy.c'
        exe = path.with_suffix('')
        path.write_text(STUBS.replace('#include "start23.h"', crc + '\n#include "start23.h"'))
        run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Werror', '-fsanitize=undefined',
             '-fno-sanitize-recover=all', '-I', str(gui), str(path), '-o', str(exe)],check=True)
        run([exe],check=True)
