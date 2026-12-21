"""Saved Wi-Fi migration, list operations and bounded failover on synthetic FatFs."""
from reconnect15test import main, CASES

EXTRA = r'''
static const char *names23[]={"Lab A","Lab B","Lab C","Lab D","Lab E","Lab F"};
static void populate23(int count){
 fresh();
 for(int i=0;i<count;i++){
   observed(i%2?ap2:ap1,i%2?CH5:CH24);
   assert(profile_write_impl(names23[i],p1));
 }
}
static void list_operations23(void){
 networks23_t v;
 fresh();original_profile();
 File original=*find_file(PROFILE13);
 assert(list_saved23(&v)==1&&!strcmp(v.names[0],s1));
 assert(!memcmp(&original,find_file(PROFILE13),sizeof original));
 stage(s2,p2,1);observed(ap2,CH24);ack();save_join15();remember_after_join13();
 assert(stored13==1);
 assert(!memcmp(find_file(PROFILE13)->b,"NXW3",4));
 assert(list_saved23(&v)==2&&!strcmp(v.names[0],s2)&&!strcmp(v.names[1],s1));
 assert(!change_saved23(&v,-1,1)&&!change_saved23(&v,2,1));
 assert(change_saved23(&v,1,0));
 assert(!change_saved23(&v,1,1)); /* UI points to an old ordering. */
 assert(list_saved23(&v)==2&&!strcmp(v.names[0],s1)&&!strcmp(v.names[1],s2));
 assert(change_saved23(&v,0,1));
 assert(list_saved23(&v)==1);matching(s2,p2);
 assert(change_saved23(&v,0,1)&&list_saved23(&v)==0);
 assert(!find_file(PROFILE13)&&!find_file(PREV13)&&!find_file(STAGE13));
 puts("PASS legacy records only migrate on save; reorder, stale view rejection and individual forget");
}
static void capacity23(void){
 networks23_t v;
 populate23(5);
 File *file=find_file(PROFILE13);
 assert(list_saved23(&v)==5&&file->size==409);
 assert(!memmem(file->b,file->size,p1,strlen(p1)));
 assert(!memmem(file->b,file->size,ap1,6)&&!memmem(file->b,file->size,ap2,6));
 for(int i=0;i<5;i++){
   assert(!strcmp(v.names[4-i],names23[i])&&room_for23(names23[i]));
   assert(!memmem(file->b,file->size,names23[i],strlen(names23[i])));
 }
 File before=*file;
 assert(!room_for23(names23[5])&&!profile_write_impl(names23[5],p1));
 assert(!memcmp(&before,file,sizeof before));
 stage(names23[5],p2,0);ack();save_join15();remember_after_join13();cleared();
 assert(!memcmp(&before,file,sizeof before));
 memset(&box,0,sizeof box);
 assert(profile_write_impl(names23[3],p2));
 assert(list_saved23(&v)==5&&!strcmp(v.names[0],names23[3]));
 network13_t net;u8 expected[32];
 assert(read_slot23(&net,0)==5);
 wpa_pmk(p2,strlen(p2),(const u8*)names23[3],strlen(names23[3]),expected);
 assert(!memcmp(net.psk,expected,32)&&blank(&net.ap,sizeof net.ap));
 assert(change_saved23(&v,3,1));
 assert(room_for23(names23[5])&&profile_write_impl(names23[5],p1));
 assert(list_saved23(&v)==5&&!strcmp(v.names[0],names23[5]));
 assert(!strcmp(v.names[1],names23[3])&&!strcmp(v.names[2],names23[4]));
 puts("PASS 5-entry capacity, no silent eviction, temporary joins, same-SSID password refresh and slot reuse");
}
static void failed_commit23(void){
 networks23_t v;
 for(int fault=0;fault<8;fault++){
   populate23(3);
   assert(list_saved23(&v)==3);
   File before=*find_file(PROFILE13);
   switch(fault){
   case 0: fail_rng=1;break;
   case 1: fail_rng=2;break;
   case 2: fail_write=1;break;
   case 3: fail_write=2;break;
   case 4: fail_readback=2;break;
   case 5: fail_rename=1;break;
   case 6: fail_rename=2;break;
   default: fail_close=2;break;
   }
   assert(!change_saved23(&v,1,1));
   assert(!memcmp(&before,find_file(PROFILE13),sizeof before));
   assert(!find_file(PREV13)&&!find_file(STAGE13));
   assert(list_saved23(&v)==3);
 }
 populate23(4);
 assert(f_rename(PROFILE13,PREV13)==FR_OK); /* lost power before commit */
 assert(write_time13(STAGE13,"junk",4,0)&&list_saved23(&v)==4);
 assert(find_file(PROFILE13)&&!find_file(PREV13));
 File *f=find_file(PROFILE13);File before=*f;
 f->b[67]^=1;
 assert(list_saved23(&v)<0&&blank(&v,sizeof v));
 assert(!profile_write_impl("Another network",p2));
 f->b[67]^=1;board++;
 assert(list_saved23(&v)<0&&!profile_write_impl(s2,p2));
 assert(!memcmp(&before,f,sizeof before));
 puts("PASS simulated failed writes, interrupted rename, wrong board and damaged profiles preserve saved credentials");
}
static void next_attempt23(unsigned result){
 box.result=result;box.done=WIFI_MBOX_DONE;
 remember_after_join13();cleared();
 assert(retry_auto15()==1);
 memset(&box,0,sizeof box);stage_auto();
 box.magic=WIFI_MBOX_MAGIC;
}
static void switch23(void){
 networks23_t v;
 populate23(3);begin_auto();
 assert(!strcmp(box.join_ssid,names23[2]));expect_hint(ap1,CH24);
 next_attempt23(WIFI_E_JOIN);
 assert(!strcmp(box.join_ssid,names23[1])&&!box.compat_join17);expect_hint(ap2,CH5);
 observed(ap2,CH5);ack();box.tls_error=1;remember_after_join13();
 assert(!retry_auto15()&&list_saved23(&v)==3&&!strcmp(v.names[0],names23[1]));
 begin_auto();expect_hint(ap2,CH5);
 next_attempt23(WIFI_E_JOIN);expect_hint(ap1,CH24);
 assert(!strcmp(box.join_ssid,names23[2]));
 /* Stop on second attempt. No call to the normal completion handler. */
 remember_after_join13();cleared();autoTry13=0;assert(!retry_auto15());
 assert(list_saved23(&v)==3&&!strcmp(v.names[0],names23[1]));
 begin_auto();assert(!strcmp(box.join_ssid,names23[1]));
 box.result=WIFI_E_IOCTL;assert(retry_auto15()==0);
 begin_auto();next_attempt23(WIFI_E_JOIN);
 assert(!strcmp(box.join_ssid,names23[2]));
 box.link_up=box.keyed=1;box.net_step=WIFI_NET_DHCP;
 next_attempt23(WIFI_OK);
 assert(!strcmp(box.join_ssid,names23[2])&&box.compat_join17);
 next_attempt23(WIFI_E_JOIN);
 assert(!strcmp(box.join_ssid,names23[0])&&!box.compat_join17&&retry_auto15()==2);
 puts("PASS per-network AP hints, fallback, successful promotion after DHCP, no switching on cancel/hardware/TLS failure");
}
static void bounds23(void){
 for(int count=1;count<=5;count++)for(int linked=0;linked<=1;linked++){
   populate23(count);begin_auto();
   int visited=0,compatible=0;
   for(int i=0;i<=count;i++){
     if(box.compat_join17){
       ++compatible;assert(!strcmp(box.join_ssid,names23[count-1]));expect_hint(NULL,0);
     }else{
       assert(visited<count&&!strcmp(box.join_ssid,names23[count-1-visited]));
       ++visited;
     }
     box.link_up=linked;box.result=linked?WIFI_OK:WIFI_E_JOIN;
     if(i<count)next_attempt23(box.result);
     else assert(retry_auto15()==2&&!autoTry13&&afterAuto13&&!retry_auto15());
   }
   assert(visited==count&&compatible==1&&write_count==count);
 }
 puts("PASS bounded failover visits every network once with at most one compatible retry, both association and DHCP");
}
/* Real manager callbacks, simulated LVGL widgets. Screen changes are
 * deferred, just like gui_show on the target. */
typedef int lv_res_t;
enum { LV_RES_OK,LV_RES_INV,DIM8,MINT8,GOLD8,BLUE8,GUI_COL_TEXT };
typedef struct widget23 lv_obj_t;
typedef lv_res_t (*click23)(lv_obj_t*);
struct widget23 {click23 fn;};
static int gui_font_20,gui_font_25;
static void (*next23)(void);
static lv_res_t (*confirm23)(lv_obj_t*,const char*);
static lv_obj_t widgets[24],*focus23;static int used23;
static char footer23[300];
static void gui_network13(void){}
static void gui_set_back(void (*fn)(void)){assert(fn==gui_network13);}
static void gui_show(void (*fn)(void)){assert(!next23);next23=fn;}
static void render23(void){assert(next23);void (*fn)(void)=next23;next23=NULL;fn();}
static lv_obj_t *page8(const char*title,int home){used23=1;focus23=NULL;return widgets;}
static void heading8(lv_obj_t*w,const char*t,const char*d){}
static void footer8(lv_obj_t*w,const char*t){assert(strlen(t)<sizeof footer23);strcpy(footer23,t);}
static void txt8(lv_obj_t*p,const int*f,int color,const char*t,int x,int y){assert(!strchr(t,'#'));}
static lv_obj_t*key8(lv_obj_t*w,int x,int y,int width,int h,click23 fn){
 assert(x>=0&&y>=0&&x+width<=1280&&y+h<=670&&used23<24);
 widgets[used23].fn=fn;return &widgets[used23++];
}
static void lv_group_focus_obj(lv_obj_t *w){focus23=w;}
static void gui_mbox(const char*note,const char**buttons,lv_res_t (*fn)(lv_obj_t*,const char*)){
 assert(!confirm23&&buttons&&*note&&!strchr(note,'#'));confirm23=fn;
}
static void gui_mbox_close(lv_obj_t *b){confirm23=NULL;}
static void connect_only23(int force){
 assert(force==1);setup_wifi23=force?2:1;
 restart();stage_auto();
 assert(!autoTry13&&!box.join_req&&!box.use_saved13);setup_wifi23=0;
}
int network_forget13(void){return forget13();}
#include "networks23_ui.h"
static void click_widget23(lv_obj_t*w){assert(w&&w->fn);w->fn(w);}
static void callbacks23(void){
 populate23(5);eraseAsk13(NULL);render23();
 assert(saved_count23==5);click_widget23(focus23);
 click_widget23(prefer_buttons23[2]);render23();
 assert(!strcmp(saved_view23.names[0],names23[2]));
 click_widget23(forget_buttons23[3]);assert(confirm23);
 confirm23(NULL,"取消");assert(!next23&&saved_count23==5);
 click_widget23(forget_buttons23[3]);confirm23(NULL,"忘记");render23();
 assert(saved_count23==4&&!strcmp(saved_view23.names[3],names23[0]));
 click_widget23(forget_buttons23[1]);
 assert(profile_write_impl("Lab #6",p2));
 confirm23(NULL,"忘记");render23();
 assert(saved_count23==5&&!strcmp(saved_view23.names[0],"Lab ?6")&&strstr(footer23,"未能"));
 board++;saved_page23();assert(saved_count23<0);
 click_widget23(&widgets[1]);board--;confirm23(NULL,"忘记");render23();
 assert(saved_count23==5);
 board++;saved_page23();click_widget23(&widgets[1]);confirm23(NULL,"忘记");render23();
 assert(saved_count23==0&&!find_file(PROFILE13));
 puts("PASS manager actions: force scan, prefer, cancel/confirm, stale list, unreadable profile, no credential in UI");
}
int main(void){
 setbuf(stdout,NULL);
 list_operations23();capacity23();failed_commit23();switch23();bounds23();callbacks23();
 return 0;
}
'''

if __name__ == '__main__':
    main(CASES.split('int main(void){')[0] + EXTRA)
