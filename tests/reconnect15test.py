"""Host-side Wi-Fi persistence and retry tests for NX Boot.

Run from the release source root, with Python 3 and GCC available. No network
or SD card access. In-memory FatFs stubs are based on profile13tests.py.
All identities, addresses, credentials, failures and board IDs are synthetic.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess


def section(text, start, stop):
    first = text.index(start)
    return text[first:text.index(stop, first)]


STUBS = r'''
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint32_t u32;typedef uint8_t u8;typedef unsigned UINT;typedef int FRESULT;
#define zalloc(n) calloc(1,n)
enum {FR_OK,FR_NO_FILE,FR_NO_PATH,FR_EXIST,FR_DISK_ERR,FA_READ=8,FA_WRITE=16,FA_CREATE_ALWAYS=32,FA_CREATE_NEW=64};
typedef struct {char name[80];u8 b[512];unsigned size;} File;
typedef File *FIL;
typedef struct{unsigned fsize;} FILINFO;
static File fs[32];
static int g_sd_ok=1,mount_err,fail_rng,fail_write,fail_rename,fail_remove,fail_close,fail_readback,write_count;
static unsigned board=11;
static int sd_mount(void){return mount_err;}
static void device13(u8 *p,unsigned domain){
 for(unsigned i=0;i<32;i++)p[i]=(u8)(board+i*5+(domain>>(8*(i&3))));
}
static int se_rng_pseudo(u8 *p,unsigned len){
 static unsigned count;
 if(fail_rng==1)return 1;
 ++count;
 for(unsigned i=0;i<len;i++)p[i]=(fail_rng==2)?0:(u8)(count+17*i);
 return 0;
}
static File *find_file(const char *path){
 for(unsigned i=0;i<32;i++)if(!strcmp(fs[i].name,path))return fs+i;
 return NULL;
}
FRESULT f_stat(const char *path,FILINFO *fi){
 File *f=find_file(path);if(!f)return FR_NO_FILE;
 if(fi)fi->fsize=f->size;
 return FR_OK;
}
static FRESULT f_open(FIL*f,const char*path,int mode){
 File *item=find_file(path);
 if(mode&FA_READ){if(!item)return FR_NO_FILE;}
 else {
  assert(mode&FA_WRITE);
  if(item&&(mode&FA_CREATE_NEW))return FR_EXIST;
  if(!item)item=find_file("");
  assert(item&&strlen(path)<sizeof item->name);
  memset(item,0,sizeof *item);strcpy(item->name,path);
 }
 *f=item;return FR_OK;
}
static FRESULT f_close(FIL*f){
 *f=NULL;
 if(fail_close&&!--fail_close)return FR_DISK_ERR;
 return FR_OK;
}
static unsigned f_size(FIL*f){return (*f)->size;}
static FRESULT f_read(FIL*f,void*dest,unsigned n,UINT*r){
 assert(n<=(*f)->size);memcpy(dest,(*f)->b,n);
 if(fail_readback&&!--fail_readback&&n)((u8*)dest)[n-1]^=1;
 *r=n;return FR_OK;
}
static FRESULT f_write(FIL*f,const void*src,unsigned n,UINT*r){
 ++write_count;assert(n<=sizeof (*f)->b);
 if(fail_write==1)return FR_DISK_ERR;
 if(fail_write==2&&n)n--;
 memcpy((*f)->b,src,n);(*f)->size=*r=n;return FR_OK;
}
static FRESULT f_rename(const char *old,const char *next){
 File *f=find_file(old);if(!f)return FR_NO_FILE;
 if(find_file(next))return FR_EXIST;
 if(fail_rename&&!--fail_rename)return FR_DISK_ERR;
 assert(strlen(next)<sizeof f->name);
 strcpy(f->name,next);return FR_OK;
}
static FRESULT f_unlink(const char *path){
 File*f=find_file(path);if(!f)return FR_NO_FILE;
 if(fail_remove&&!--fail_remove)return FR_DISK_ERR;
 memset(f,0,sizeof *f);return FR_OK;
}

#include <stdbool.h>
#include "wifi_mbox.h"
#define s_printf sprintf
static int f_mkdir(const char *path){(void)path;return FR_OK;}
static wifi_mbox_t box;
static volatile wifi_mbox_t *const W=&box;
static int autoTry13,wantSave13,stored13,afterAuto13,retry15,hint_saved16,setup_wifi23;
static char s_pick_ssid[33],s_pick_psk[65];
static bool s_pick_ready;
static int writes_by_join;
static unsigned publishes;
static unsigned now_us16(void){return 1234u;}
static void read_channel16(void){}
static void require_link16(void){}
static void mbox_flush(void){publishes++;}
static char s_log[200];
static void lv_label_set_text(char*dst,const char*text){
 assert(strlen(text)<sizeof s_log);
 strcpy(dst,text);
}
'''

INCLUDES = r'''
#define remember13 profile_write_impl
#include "profile13.h"
#undef remember13
#include "source14.h"
static int remember13(const char*ssid,const char*password){
 writes_by_join++;
 return profile_write_impl(ssid,password);
}
'''+r'''static const char *s1="Fictional lab A",*p1="demo-only-0042";
static const char *s2="Fictional lab B",*p2="demo-only-0084";
static void fresh(void){
 memset(fs,0,sizeof fs);memset(&box,0,sizeof box);
 board=11;g_sd_ok=1;mount_err=fail_rng=fail_write=fail_rename=fail_remove=fail_close=fail_readback=0;
 write_count=0;zone13=2000;disabled13=0;
}
static void matching(const char*s,const char*p){
 network13_t net;
 u8 expected[32];
 assert(profile13(&net)==1&&!strcmp(net.ssid,s));
 wpa_pmk(p,strlen(p),(const u8*)s,strlen(s),expected);
 assert(!memcmp(net.psk,expected,sizeof expected));
 File*f=find_file(PROFILE13);
 assert(f&&f->size==sizeof(sealed13_t));
 assert(!memmem(f->b,f->size,p,strlen(p)));
 assert(!memmem(f->b,f->size,s,strlen(s)));
 assert(!memmem(f->b,f->size,expected,sizeof expected));
}
static void expect_empty(int rc){
 network13_t net,empty={0};memset(&net,0xff,sizeof net);
 assert(profile13(&net)==rc&&!memcmp(&net,&empty,sizeof net));
}
'''

CASES = r'''
static const char private_marker[]="synthetic-only-source-marker";
static void reset_gui(void){
 memset(&box,0,sizeof box);
 s_log[0]=0;
 memset(s_pick_psk,0,sizeof s_pick_psk);
 memset(s_pick_ssid,0,sizeof s_pick_ssid);
 wantSave13=stored13=afterAuto13=retry15=autoTry13=disabled13=hint_saved16=0;
 s_pick_ready=false;
}
static void stage(const char*ssid,const char*pass,int save){
 reset_gui();
 read_prefs14();
 writes_by_join=0;
 box.magic=box.in_magic=WIFI_MBOX_MAGIC;
 box.join_req=1;
 strcpy(s_pick_ssid,ssid);
 strcpy(s_pick_psk,pass);
 strcpy(box.join_ssid,ssid);
 strcpy(box.join_psk,pass);
 strcpy(box.source_token,private_marker);
 wantSave13=save;s_pick_ready=true;
}
static void ack(void){
 box.keyed=box.link_up=1;
 box.net_step=WIFI_NET_BOUND;
 box.ip_addr=0xc0000201u;
}
static int blank(const void *src,size_t len){
 const unsigned char *s=src;
 while(len--)if(*s++)return 0;
 return 1;
}
static void cleared(void){
 assert(blank(s_pick_psk,sizeof s_pick_psk));
 assert(blank(box.join_psk,sizeof box.join_psk));
 assert(blank(box.saved_psk13,sizeof box.saved_psk13));
 assert(blank(box.source_token,sizeof box.source_token));
 assert(!box.use_saved13&&!s_pick_ready&&!wantSave13);
}
static void restart_before_finish(void){
 fresh();stage(s1,p1,1);
 save_join15();assert(!write_count&&!stored13);
 box.link_up=box.keyed=1;box.net_step=WIFI_NET_DHCP;
 publish_lease(1,0xc0000201u);
 assert(!publishes&&!box.ip_addr&&box.net_step==WIFI_NET_DHCP);
 save_join15();assert(!write_count&&!stored13);
 box.ip_addr=0xc0000201u;
 save_join15();assert(!write_count&&!stored13);
 box.net_step=WIFI_NET_BOUND;box.ip_addr=0;
 save_join15();assert(!write_count&&!stored13);
 box.ip_addr=0xc0000201u;box.keyed=0;
 save_join15();assert(!write_count&&!stored13);
 box.keyed=1;box.ip_addr=0;
 publish_lease(2,0xc0000201u);
 assert(publishes==1&&box.ip_addr==0xc0000201u&&box.net_step==WIFI_NET_BOUND&&box.lease_us16==1234u);
 publish_lease(2,0xc0000201u);
 assert(publishes==1&&!box.done);
 save_join15();
 assert(stored13==1&&write_count==1&&writes_by_join==1);
 assert(!strcmp(box.source_token,private_marker));
 assert(blank(s_pick_psk,sizeof s_pick_psk)&&!wantSave13&&!s_pick_ready);
 assert(!strcmp(box.join_psk,p1)&&strstr(join_status15(),"已记住"));
 assert(!box.done);
 /* Simulate abruptly losing RAM, with no stop/finish callback. */
 restart();
 assert(autoTry13==1);matching(s1,p1);
 stage_auto();assert(box.join_req&&box.use_saved13&&!strcmp(box.join_ssid,s1));
 assert(blank(box.join_psk,sizeof box.join_psk));
 network13_t net;assert(profile13(&net)==1&&!memcmp(box.saved_psk13,net.psk,32));
 ack();remember_after_join13();cleared();assert(write_count==1);
 puts("PASS no save before authenticated address; abrupt restart while downloading reads the committed profile");
}
static void finish_paths(void){
 for(int scenario=0;scenario<4;scenario++){
  fresh();stage(s1,p1,1);ack();
  for(int t=0;t<20;t++)save_join15();
  assert(stored13==1&&writes_by_join==1&&write_count==1);
  assert(!strcmp(box.source_token,private_marker));
  if(scenario!=2)box.done=WIFI_MBOX_DONE;
  if(scenario==0){box.release=4;box.tls_error=123;}
  if(scenario==1){box.release=2;box.http=503;}
  if(scenario==3)box.net_step=WIFI_NET_REACHED;
  remember_after_join13();
  remember_after_join13();
  cleared();assert(stored13==1&&writes_by_join==1&&write_count==1);
  assert(retry_auto15()==0);
  restart();assert(autoTry13==1);matching(s1,p1);
 }
 fresh();stage(s1,p1,1);ack();
 /* CPU finished before the next GUI tick. */
 remember_after_join13();remember_after_join13();
 cleared();assert(stored13==1&&writes_by_join==1&&write_count==1);
 matching(s1,p1);
 puts("PASS TLS failure, package failure, cancellation, success and stop-before-first-tick save exactly once");
}
static void one_time(void){
 fresh();stage(s1,p1,0);ack();save_join15();remember_after_join13();cleared();
 assert(stored13==0&&!write_count&&!writes_by_join);
 assert(strstr(join_status15(),"仅本次"));
 restart();assert(!autoTry13);expect_empty(0);
 assert(profile_write_impl(s1,p1));
 stage(s2,p2,0);ack();save_join15();remember_after_join13();cleared();
 assert(!stored13&&write_count==1&&!writes_by_join);
 restart();assert(autoTry13);matching(s1,p1);
 stage(s2,p2,1);box.link_up=1;box.keyed=1;box.net_step=WIFI_NET_DHCP;
 save_join15();remember_after_join13();cleared();assert(stored13==0&&write_count==1);
 restart();assert(autoTry13);matching(s1,p1);
 puts("PASS one-time joins and incomplete DHCP never save or replace the prior network");
}
static void invalid_profile(void){
 for(int fault=0;fault<2;fault++){
  fresh();assert(profile_write_impl(s1,p1));File*item=find_file(PROFILE13);assert(item);
  if(fault==0)board=12;else item->b[0]^=1;
  File before=*item;
  restart();assert(!autoTry13);expect_empty(-1);assert(s_log[0]);
  stage(s2,p2,1);ack();save_join15();
  assert(stored13==-2&&strstr(join_status15(),"忘记"));
  assert(!strcmp(box.source_token,private_marker));
  remember_after_join13();cleared();
  assert(write_count==1&&!memcmp(&before,item,sizeof before));
  restart();assert(!autoTry13);
  if(fault==0){board=11;matching(s1,p1);}
  assert(forget13());
  stage(s2,p2,1);ack();save_join15();remember_after_join13();
  restart();assert(autoTry13);matching(s2,p2);
 }
 puts("PASS corrupt or foreign profiles are retained and flagged; explicit forget permits replacement");
}
static void write_failure(void){
 fresh();assert(profile_write_impl(s1,p1));stage(s2,p2,1);ack();
 fail_write=1;save_join15();
 assert(stored13==-1&&strstr(join_status15(),"未保存"));
 assert(!strcmp(box.source_token,private_marker));
 for(int t=0;t<20;t++)save_join15();
 assert(write_count==2);
 remember_after_join13();cleared();
 assert(stored13==-1&&write_count==2);
 fail_write=0;restart();assert(autoTry13);matching(s1,p1);
 puts("PASS write failure is visible, is not retried on every tick and preserves the old network");
}
static void optout(void){
 fresh();assert(prefs_save13(1,480));
 stage(s1,p1,1);ack();save_join15();remember_after_join13();
 assert(stored13==1&&strstr(join_status15(),"关闭"));
 restart();assert(disabled13&&!autoTry13);matching(s1,p1);
 stage_auto();assert(!box.join_req&&!box.use_saved13);
 assert(prefs_save13(0,480));restart();assert(!disabled13&&autoTry13);
 const char*ini="[network]\nauto_connect=0\n";
 assert(write_time13(CFG14,ini,strlen(ini),0));
 restart();assert(disabled13&&!autoTry13);matching(s1,p1);
 assert(set_source14(4,NULL,0,480));
 restart();assert(!disabled13&&autoTry13);
 puts("PASS preferences and config.ini opt-out prevent auto-join while retaining the remembered profile");
}
static const u8 ap1[]={2,1,2,3,4,5},ap2[]={2,6,7,8,9,10};
enum { CH24=0x1006, CH5=0xE22A }; /* 2.4 GHz ch6, 5 GHz 80 MHz ch44 (centre 42). */
static void begin_auto(void){
 restart();assert(autoTry13&&!retry15);
 stage_auto();assert(box.join_req&&box.use_saved13);
 box.magic=WIFI_MBOX_MAGIC;
}
static void observed(const u8 *ap,unsigned cs){
 memcpy(box.join_bssid,ap,6);
 box.connected_chanspec16=cs;
}
static void expect_hint(const u8 *ap,unsigned cs){
 assert(box.hint_chanspec16==cs);
 if(cs)assert(!memcmp(box.hint_bssid16,ap,6));
 else assert(blank(box.hint_bssid16,sizeof box.hint_bssid16));
}
static void original_profile(void){
 /* Explicit 0.16.1 wire layout, independent of the new struct. */
 u8 data[65]={0},file[109]="NXW1",key[32];
 strcpy((char*)data,s1);wpa_pmk(p1,strlen(p1),(const u8*)s1,strlen(s1),data+33);
 device13(key,0x3157504eu);memset(file+4,0xa5,24);
 crypto_aead_lock(file+44,file+28,key,file+4,file,4,data,sizeof data);
 assert(write_time13(PROFILE13,file,sizeof file,0));
}
static void upgrade(void){
 fresh();original_profile();
 begin_auto();expect_hint(NULL,0);assert(!strcmp(box.join_ssid,s1));
 observed(ap1,CH5);box.link_up=box.keyed=1;
 box.net_step=WIFI_NET_DHCP;save_join15();assert(write_count==1);
 ack();save_join15();assert(write_count==2);
 matching(s1,p1);
 File*f=find_file(PROFILE13);
 assert(!memcmp(f->b,"NXW2",4)&&!memmem(f->b,f->size,ap1,6));
 begin_auto();expect_hint(ap1,CH5);
 observed(ap1,CH5);ack();remember_after_join13();assert(write_count==2);
 /* Roaming: abandon stale hint, try once with no AP restrictions. */
 begin_auto();expect_hint(ap1,CH5);
 box.hint_used16=1;box.result=WIFI_E_JOIN;box.done=WIFI_MBOX_DONE;
 remember_after_join13();assert(retry_auto15()==1&&autoTry13);
 memset(&box,0,sizeof box);stage_auto();box.magic=WIFI_MBOX_MAGIC;
 assert(box.use_saved13&&box.compat_join17);expect_hint(NULL,0);
 observed(ap2,CH24);ack();box.tls_error=123;
 remember_after_join13();assert(write_count==3);
 begin_auto();expect_hint(ap2,CH24);matching(s1,p1);
 observed(ap2,CH5);ack();save_join15();assert(write_count==4);
 begin_auto();expect_hint(ap2,CH5);
 assert(forget13());restart();assert(!autoTry13);expect_empty(0);
 assert(!find_file(STAGE13)&&!find_file(PREV13));
 puts("PASS NXW1 migrates only on a confirmed lease, unchanged AP skips writes, Mesh fallback replaces the hint");
}
static void cache_guards(void){
 fresh();stage(s1,p1,1);observed(ap1,CH5);ack();save_join15();assert(write_count==1);
 begin_auto();expect_hint(ap1,CH5);
 /* Don't persist a new hint after a one-time join or an SD profile swap. */
 stage(s1,p1,0);observed(ap2,CH24);ack();remember_after_join13();
 begin_auto();expect_hint(ap1,CH5);
 strcpy(box.join_ssid,s2);observed(ap2,CH24);ack();save_join15();
 begin_auto();expect_hint(ap1,CH5);
 box.saved_psk13[0]^=1;observed(ap2,CH24);ack();save_join15();
 begin_auto();expect_hint(ap1,CH5);assert(write_count==1);
 /* Invalid channel metadata is optional; malformed files are not. */
 observed(ap2,0);ack();save_join15();assert(write_count==1);
 begin_auto();expect_hint(ap1,CH5);
 File*f=find_file(PROFILE13);assert(f);
 f->b[f->size-1]^=1;restart();assert(!autoTry13);expect_empty(-1);
 f->b[f->size-1]^=1;f->size-=8;expect_empty(-1);
 memcpy(f->b,"NXW1",4);expect_empty(-1);
 fresh();original_profile();f=find_file(PROFILE13);
 f->b[44]^=1;restart();assert(!autoTry13);expect_empty(-1);
 puts("PASS one write on first save, one-time and unrelated credentials cannot change hints, tampered profiles rejected");
}
static void cache_faults(void){
 for(int fault=0;fault<6;fault++){
  fresh();stage(s1,p1,1);observed(ap1,CH5);ack();save_join15();
  begin_auto();observed(ap2,CH24);ack();
  if(fault<2)fail_rng=fault+1;
  else if(fault<4)fail_write=fault-1;
  else if(fault==4)fail_readback=2;
  else fail_rename=2;
  save_join15();fail_rng=fail_write=fail_readback=fail_rename=0;
  save_join15();remember_after_join13();assert(write_count<=2);
  begin_auto();expect_hint(ap1,CH5);matching(s1,p1);
  assert(!find_file(STAGE13)&&!find_file(PREV13));
 }
 puts("PASS failed nonce generation, SD writes, readback and rename preserve the previous credentials and hint");
}
static void hint_fields(void){
 const u8 zero[6]={0},multicast[6]={1},broadcast[6]={255,255,255,255,255,255};
 assert(!valid_hint16(NULL,CH5)&&!valid_hint16(zero,CH5));
 assert(!valid_hint16(multicast,CH5)&&!valid_hint16(broadcast,CH5));
 const unsigned good[]={CH24,CH5,0x1001,0x100E,0x1803,0x190B,0xD024,0xD040,0xD064,0xD090,0xD095,0xD0B1,0xEF32};
 const unsigned bad[]={0,1,0x1000,0x100F,0x1106,0x1802,0x190C,0x200A,0x5006,0x9006,0xD000,
  0xD021,0xD025,0xD044,0xD094,0xD096,0xD0B5,0xDA26,0xE42A,0xE032,0xF02A,0x1D024};
 for(unsigned i=0;i<sizeof good/sizeof *good;i++)assert(valid_hint16(ap1,good[i]));
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(!valid_hint16(ap1,bad[i]));
 puts("PASS AP hints require unicast BSSID, valid band, centre channel, bandwidth and sideband");
}
static void attempts(void){
 const unsigned cases[][4]={
  /* result, detail, directed, expected: 0 stop, 1 retry once, 2 show choices */
  {WIFI_E_4WAY,1,0,1},{WIFI_E_4WAY,3,0,1},{WIFI_E_4WAY,2,0,1},
  {WIFI_E_JOIN,0,0,1},{WIFI_E_PSK,0,0,1},{WIFI_OK,0,0,1},
  {WIFI_E_JOIN,0,1,1},{WIFI_E_PSK,0,1,1},{WIFI_E_4WAY,2,1,1},
  {WIFI_OK,0,1,1},{WIFI_E_IOCTL,0,1,0},{WIFI_E_NOLINK,0,0,0}
 };
 fresh();assert(profile_write_impl(s1,p1));
 for(unsigned i=0;i<sizeof cases/sizeof *cases;i++){
  begin_auto();box.done=WIFI_MBOX_DONE;
  box.result=cases[i][0];box.detail=cases[i][1];box.hint_used16=cases[i][2];
  int action=retry_auto15();assert(action==(int)cases[i][3]);
  if(action==1){assert(autoTry13&&retry15);assert(retry_auto15()==2);}
  if(action){assert(!autoTry13&&afterAuto13);assert(retry_auto15()==0);}
 }
 begin_auto();box.done=WIFI_MBOX_DONE;
 ack();box.release=4;box.tls_error=123;
 assert(retry_auto15()==0);
 box.ip_addr=0;box.join_req=0;assert(retry_auto15()==0);
 autoTry13=0;box.join_req=1;assert(retry_auto15()==0);
 puts("PASS saved association/auth/DHCP failures retry once, no manual, scan, TLS or hardware cold retry");
}
static void dhcp_recovery17(void){
 /* Reproduce the device trace with a real NXW1 input, no known AP.
  * Reaching KEYED is insufficient to save or discard a profile. */
 fresh();original_profile();begin_auto();expect_hint(NULL,0);
 assert(!box.compat_join17);
 box.done=WIFI_MBOX_DONE;box.keyed=box.link_up=1;
 box.net_step=WIFI_NET_DHCP;box.dhcp_ms=4800;
 remember_after_join13();
 assert(retry_auto15()==1&&write_count==1);
 memset(&box,0,sizeof box);stage_auto();expect_hint(NULL,0);
 assert(box.compat_join17&&box.use_saved13&&!strcmp(box.join_ssid,s1));
 box.magic=WIFI_MBOX_MAGIC;box.done=WIFI_MBOX_DONE;ack();remember_after_join13();
 assert(!retry_auto15()&&write_count==1);
 begin_auto();assert(!box.compat_join17);
 /* The second failure must show an explicit choice instead of scanning. */
 assert(retry_auto15()==1);memset(&box,0,sizeof box);stage_auto();
 assert(box.compat_join17&&retry_auto15()==2&&!autoTry13);
 assert(!retry_auto15()&&write_count==1&&!memcmp(find_file(PROFILE13)->b,"NXW1",4));
 begin_auto();fail_readback=1;stage_auto();assert(!autoTry13&&unreadable15);
 puts("PASS old profile survives DHCP timeout, compatible recovery, failure choices and read error");
}
int main(void){
 setbuf(stdout,NULL);
 fresh();
 settings14 cfg;unsigned keep;
 assert(config14(&cfg)&&cfg.use&&cfg.fallback&&!strcmp(cfg.url,"https://1.15.230.234/nxboot/"));
 assert(safe_prefix14(cfg.url)&&!safe_prefix14("https://1.15.230.235/nxboot/"));
 strcpy((char*)original13,"[update]\nsource=github\n");
 defaults14(&cfg);assert(parse14(&cfg,strlen((char*)original13),&keep)&&!cfg.use);
 strcpy((char*)original13,"[update]\nsource=custom\ntoken=private\n");
 defaults14(&cfg);assert(!parse14(&cfg,strlen((char*)original13),&keep));
 restart_before_finish();finish_paths();one_time();invalid_profile();write_failure();optout();attempts();
 hint_fields();upgrade();cache_guards();cache_faults();dhcp_recovery17();
 return 0;
}
'''


def main(cases=CASES):
    root = Path.cwd() / 'hw'
    gui = root / 'gui'
    util = (root / 'third_party/hekate/bdk/utils/util.c').read_text()
    timer = (gui / 'time13.h').read_text()
    wifi = (gui / 'gui_wifi.c').read_text()
    cpu = (root / 'cpu_wifi/wifi.c').read_text()
    # Compile real save/clear/retry decisions and the GUI's automatic selection expression.
    scan = wifi[wifi.index('void gui_wifi_scan(void)'):]
    startup = section(scan, 'network13_t n;', 'if(autoTry13||!expert11)')
    publish = section(cpu, 'if (net_bound15(&s_net)', 'if ((W->ip_addr && s_net.gw_known)')
    auto = section(wifi, 'if(autoTry13&&!disabled13)', 'saved=NULL;failed12=0;')
    source = '\n'.join([
        STUBS,
        '#define NET_HOST\n#include "cpu_wifi/net.h"\nstatic int unreadable15;',
        section(util, 'u32 crc32_calc', 'int qsort_compare_int'),
        section(timer, '#define MAX_INI13', 'static int valid_utc13'),
        section(timer, 'static u32 checksum13', 'static int load_stamp13'),
        INCLUDES,
        section(wifi, 'static u32 _decode(', 'static void _escape('),
        section(wifi, 'static void _sanitize(', '#include <utils/util.h>'),
        section(wifi, 'int list_saved23(', 'static const char*clock_report13'),
        section(wifi, 'static void clear_input13(void)', 'int network_info13('),
        'static void reset_gui(void);',
        'static void restart(void){reset_gui();read_prefs14();\n' + startup + '\n}',
        'static void stage_auto(void){\n' + auto + '\n}',
        'static void publish_lease(unsigned phase,unsigned ip){\n'
        ' int psk=0;net_t s_net={.dhcp_phase=phase,.ip=ip,.dhcp_ms=225};\n' + publish + '\n}',
        cases,
    ])
    with TemporaryDirectory(prefix='reconnect15-') as work:
        test = Path(work) / 'test.c'
        exe = Path(work) / 'verify'
        test.write_text(source, encoding='utf-8')
        subprocess.run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Werror',
                        '-Wno-unused-function', '-Wno-unused-variable',
                        '-DWPA_HOST', '-DTEST_PROFILE13', '-fsanitize=undefined',
                        '-fno-sanitize-recover=all', '-I'+str(gui), '-I'+str(root),
                        test, root / 'cpu_wifi/wpa.c', gui / 'monocypher.c', '-o', exe],
                       cwd=work, check=True)
        subprocess.run([exe], cwd=work, check=True)


if __name__ == '__main__':
    main()
