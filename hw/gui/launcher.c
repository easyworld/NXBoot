#include "gui.h"
#include "../ui_menu.h"
#include <utils/ini.h>
#include <storage/sd.h>
#include <storage/emmc.h>
#include <utils/util.h>
#include <strings.h>
#include "layout14.h"
#include "wifi_timing16.h"
extern void gui_launcher(void);
extern void gui_network13(void);
unsigned nx_install,nx_required,nx_installed;
extern int nx_recover(int);
static int recovery,question;
int expert11;
static void advanced11(void);
static void preferences_page23(void),welcome23(void),startup23(void),reminder23(lv_obj_t*);
static void remember_target23(void),restore_page23(void),diagnose_page23(void),device_page23(void);
static int first23=1,settings_error23,bad_settings23;
/* Keep the wizard's caller across Wi-Fi, update and preference screens. */
static enum { SETUP_NONE23, SETUP_FIRST23, SETUP_MANUAL23 } setup_run23;
int setup_wifi23;
static int repair_recover23(void);
extern int batch_recover23(int),batch_backup23(void);
extern void notice_stop23(void);
extern int notice_poll23(void);
extern unsigned notice_now23(void);
extern int rescue_boot23(void),primary_boot23(void);
static lv_res_t open_settings23(lv_obj_t*b){gui_show(preferences_page23);return LV_RES_INV;}
static lv_res_t welcome_open23(lv_obj_t*b){setup_run23=SETUP_MANUAL23;gui_show(welcome23);return LV_RES_INV;}
static lv_res_t diagnose23(lv_obj_t*b){gui_show(diagnose_page23);return LV_RES_INV;}
static lv_res_t device23(lv_obj_t*b){gui_show(device_page23);return LV_RES_INV;}
static lv_res_t restore23(lv_obj_t*b){gui_show(restore_page23);return LV_RES_INV;}
static const char *apps11[4]={"Atmosphere","Hekate","兼容性数据","NX Boot"};

unsigned component9;
extern int self_recover(int);
extern unsigned latest10(unsigned);
extern void load10(void);
#define SELFVER 0x00170300u
static unsigned on_sd12=SELFVER;
static int switched_gui23;
void self_version12(unsigned v){on_sd12=v;switched_gui23=1;}
extern void db_load9(void);
extern unsigned range9(const unsigned char*,unsigned*),revision9(void);
extern int support15(unsigned,unsigned,unsigned,unsigned,unsigned),hk_recover(int);
void component_page9(void);
static const char *names[]={"Hekate","真实系统的自制模式","虚拟系统","原版系统","其他启动工具"};
static const char *hk[]={"bootloader/update.bin","bootloader/payloads/hekate.bin","hekate.bin"};
static lv_obj_t *msg,*actions[5];
static char extras[32][96],picked[5][48];
static unsigned nextra,pos,slot[5],pending,limit,ams;
static unsigned config13;
static unsigned get32le(const u8*b){return b[0]|b[1]<<8|b[2]<<16|(u32)b[3]<<24;}
static int read_at(const char*path,u32 off,void*b,u32 len){
 FIL f;UINT n=0;
 if(f_open(&f,path,FA_READ)!=FR_OK)return 0;
 int ok=f_lseek(&f,off)==FR_OK&&f_read(&f,b,len,&n)==FR_OK&&n==len;
 return f_close(&f)==FR_OK&&ok;
}
static int package(void){
 u8 b[32];FILINFO info;
 const char*p="atmosphere/package3";
 limit=ams=0;
 if(f_stat(p,&info)!=FR_OK||info.fsize<64||!read_at(p,0,b,8))return 0;
 u32 off=get32le(b+4);
 if(off>info.fsize-32||!read_at(p,off,b,32)||memcmp(b,"FSS0",4)||get32le(b+4)!=info.fsize)return 0;
 limit=get32le(b+20);ams=get32le(b+24);return ams&&limit;
}
static u8 sector[512] __attribute__((aligned(64)));
enum { HOS_UNKNOWN, HOS_ESTIMATE, HOS_EXACT };
enum { MEDIA_BAD, MEDIA_SYS, MEDIA_RAW, MEDIA_FILE };
typedef struct {unsigned lo,hi,accuracy;char build[9];} Hos15;
#define MAXEMU 24
typedef struct {
 char path[56],label[48],id[8];
 unsigned base,media,index,path_match;
 Hos15 hos;
} Target;
static Target targets[MAXEMU];
static unsigned nt,choice,hkver;
static Hos15 real15;

/* A linked platform provider must verify the provenance, current image and
 * ownership of a directly readable version before returning 1. No SD sidecar
 * or global host version qualifies. The stock RCM build has no such provider. */
extern int trusted_hos15(unsigned media,const char*path,unsigned base,unsigned*version)
 __attribute__((weak));
static int direct15(Hos15*out,unsigned media,const char*path,unsigned base){
 unsigned v=0;
 if(!trusted_hos15||trusted_hos15(media,path,base,&v)!=1||
    !(v>>24)||(v>>24)==255||(v&255))return 0;
 out->lo=out->hi=v;out->accuracy=HOS_EXACT;return 1;
}
static int estimate15(Hos15*out){
 const u8 *d=sector+16;
 unsigned hi=0,lo=range9(d,&hi);
 if(!lo){d=sector+0x180;lo=range9(d,&hi);}
 if(!lo||hi<lo){
  /* Unknown build as opposed to a missing/unreadable target. */
  out->build[0]='?';return 0;
 }
 memcpy(out->build,d,8);out->build[8]=0;
 out->lo=lo;out->hi=hi;out->accuracy=HOS_ESTIMATE;return 1;
}
static int sysver(Hos15*out){
 memset(out,0,sizeof *out);
 if(!g_emmc_ok)return 0;
 if(direct15(out,MEDIA_SYS,"sysMMC",0))return 1;
 if(sdmmc_storage_set_mmc_partition(&emmc_storage,1))return 0;
 int err=sdmmc_storage_read(&emmc_storage,0x800,1,sector);
 if(sdmmc_storage_set_mmc_partition(&emmc_storage,0)||err)return 0;
 return estimate15(out);
}
static int same15(const Hos15*a,const Hos15*b){
 return a->lo&&a->lo==b->lo&&a->hi==b->hi&&a->accuracy==b->accuracy&&!memcmp(a->build,b->build,9);
}

static unsigned hk_header(const u8*p){
 if(memcmp(p,"ICTC",4))return 0;
 unsigned v=0;for(int i=4;i<7;i++){if(p[i]<'0'||p[i]>'9')return 0;v=(v<<8)|(p[i]-'0');}
 return v<<8;
}
static unsigned hk_scan(void){
 u8 h[8];FILINFO fi;
 for(unsigned i=0;i<ARRAY_SIZE(hk);i++)
  if(f_stat(hk[i],&fi)==FR_OK&&fi.fsize>=0x120&&fi.fsize<=0x2ff00)
   return read_at(hk[i],0x118,h,8)?hk_header(h):0;
 return 0;
}
static int target_read(Target*t){
 char p[100];FILINFO fi;u8 raw[4];
 memset(&t->hos,0,sizeof t->hos);t->base=0;t->media=MEDIA_BAD;
 s_printf(p,"%s/raw_based",t->path);
 FRESULT r=f_stat(p,&fi);
 if(r==FR_OK){
  t->media=MEDIA_RAW;
  if((fi.fattrib&AM_DIR)||fi.fsize!=4||!read_at(p,0,raw,4))return 0;
  unsigned base=get32le(raw);
  if(!base||sd_storage.sec_cnt<=0x800||base>=sd_storage.sec_cnt-0x800)return 0;
  s_printf(p,"%s/file_based",t->path);
  if(f_stat(p,&fi)!=FR_NO_FILE){t->media=MEDIA_BAD;return 0;}
  t->base=base;
  if(direct15(&t->hos,t->media,t->path,t->base))return 1;
  if(sdmmc_storage_read(&sd_storage,base+0x800,1,sector))return 0;
 }else if(r==FR_NO_FILE){
  s_printf(p,"%s/file_based",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR))return 0;
  t->media=MEDIA_FILE;
  s_printf(p,"%s/eMMC/00",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR)||fi.fsize<512)return 0;
  if(direct15(&t->hos,t->media,t->path,0))return 1;
  s_printf(p,"%s/eMMC/BOOT0",t->path);
  if(!read_at(p,0x100000,sector,512))return 0;
 }else return 0;
 return estimate15(&t->hos);
}

static int safe9(const char*s){
 if(!*s)return 0;
 for(;*s;s++)if(!((*s>='0'&&*s<='9')||(*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||*s=='_'||*s=='-'))return 0;
 return 1;
}
static void enumerate9(void){
 nt=choice=0;memset(targets,0,sizeof targets);DIR d;FILINFO fi;
 if(f_opendir(&d,"emuMMC")!=FR_OK)return;
 while(nt<MAXEMU&&f_readdir(&d,&fi)==FR_OK&&fi.fname[0]){
  if(!(fi.fattrib&AM_DIR)||strlen(fi.fname)>40||!safe9(fi.fname))continue;
  Target*t=&targets[nt];s_printf(t->path,"emuMMC/%s",fi.fname);
  char p[100];FILINFO marker;s_printf(p,"%s/raw_based",t->path);
  if(f_stat(p,&marker)!=FR_OK){
   s_printf(p,"%s/file_based",t->path);
   if(f_stat(p,&marker)!=FR_OK)continue;
  }
  target_read(t);nt++;
 }
 f_closedir(&d);
 for(unsigned i=0;i<nt;i++)for(unsigned k=i+1;k<nt;k++){
  if(strcmp(targets[i].path,targets[k].path)>0){Target tmp=targets[k];targets[k]=targets[i];targets[i]=tmp;}
 }
 /* Swaps during sorting can skip a pair. Check every pair after sorting. */
 for(unsigned i=0;i<nt;i++)for(unsigned k=i+1;k<nt;k++){
  if(targets[i].base&&targets[i].base==targets[k].base){
   memset(&targets[i].hos,0,sizeof(Hos15));memset(&targets[k].hos,0,sizeof(Hos15));
  }
 }
}
static int unique9(link_t*list,const char*id){
 unsigned count=0;
 LIST_FOREACH_ENTRY(ini_sec_t,s,list,link){
  if(s->type!=INI_CHOICE)continue;
  LIST_FOREACH_ENTRY(ini_kv_t,k,&s->kvs,link)if(!strcmp(k->key,"id")&&!strcmp(k->val,id))count++;
 }
 return count==1;
}
static void entries(void){
 LIST_INIT(list);
 config13=0;
 if(ini_parse(&list,"bootloader/hekate_ipl.ini",false))return;
 config13=1;
 unsigned i=0;
 LIST_FOREACH_ENTRY(ini_sec_t,sec,&list,link){
  if(sec->type!=INI_CHOICE)continue;
  if(!i){if(strcmp(sec->name,"config"))break;config13=2;i++;continue;}
  if(i>255||!strcmp(sec->name,"config"))break;
  int stock=0,sys=0,emu=0,pkg=0,bad=0;unsigned flags=0;
  const char*path=NULL,*id=NULL;
  LIST_FOREACH_ENTRY(ini_kv_t,kv,&sec->kvs,link){
   const char*k=kv->key,*v=kv->val;
   unsigned bit=!strcmp(k,"stock")?1:!strcmp(k,"emummc_force_disable")?2:!strcmp(k,"emummcforce")?4:0;
   if(bit){
    if((flags&bit)||(strcmp(v,"0")&&strcmp(v,"1")))bad=1;
    flags|=bit;if(bit==1)stock=*v=='1';if(bit==2)sys=*v=='1';if(bit==4)emu=*v=='1';
   }
   if(!strcmp(k,"id")){if(id)bad=1;id=v;}
   if(!strcmp(k,"emupath")){if(path)bad=1;path=v;}
   if(!strcmp(k,"pkg3")||!strcmp(k,"fss0")){
    if(strcasecmp(v,"atmosphere/package3")&&strcasecmp(v,"/atmosphere/package3"))bad=1;
    pkg++;
   }
   if(!strcmp(k,"payload")||!strcmp(k,"l4t")||!strcmp(k,"boot_prefixes"))bad=1;
  }
  unsigned type=stock?3:emu?2:1;
  if(!bad&&sys!=emu&&!(stock&&emu)&&pkg==1&&strlen(sec->name)<48){
   if(!emu&&!path&&!slot[type]){slot[type]=i;strcpy(picked[type],sec->name);}
   if(emu&&(!id||(safe9(id)&&strlen(id)<8&&unique9(&list,id)))){
    for(unsigned j=0;j<nt;j++){
     Target*t=&targets[j];
     if(path&&strcasecmp(path,t->path))continue;
     if(t->index&&(!path||t->path_match))continue;
     t->index=i;t->path_match=path!=NULL;strcpy(t->label,sec->name);strcpy(t->id,id?id:"");
    }
   }
  }
  i++;
 }
 ini_free(&list);
}
static int encode9(u8*cfg,Target*t){
 if(!t->hos.lo||!t->index||t->index>255)return 0;
 memset(cfg,0,0x84);
 cfg[0]=BOOT_CFG_AUTOBOOT_EN;
 if(t->id[0]){cfg[0]|=BOOT_CFG_FROM_ID;strcpy((char*)cfg+4,t->id);}
 else cfg[1]=t->index;
 if(!t->path_match){cfg[0]|=BOOT_CFG_TO_EMUMMC;strcpy((char*)cfg+12,t->path);}
 return 1;
}
static int recheck9(u8*cfg){
 Target before=targets[choice],now=before;
 if(!target_read(&now)||now.base!=before.base||now.media!=before.media||!same15(&now.hos,&before.hos))return 0;
 for(unsigned i=0;i<nt;i++){targets[i].index=targets[i].path_match=0;targets[i].id[0]=0;}
 entries();
 Target*t=&targets[choice];
 return t->index==before.index&&t->path_match==before.path_match&&!strcmp(t->id,before.id)&&
  !strcmp(t->label,before.label)&&encode9(cfg,t);
}
static int same_real11(unsigned which){
 unsigned old=slot[which];char original[48];strcpy(original,picked[which]);
 Hos15 current;
 if(!old||sd_mount()||!sysver(&current)||!same15(&current,&real15))return 0;
 slot[which]=0;entries();
 return slot[which]==old&&!strcmp(original,picked[which]);
}
static const char*stat9(int s){return s>0?"OK":s<0?"No":"?";}
static int supports15(unsigned kind,unsigned v,const Hos15*h,unsigned cap){
 if(!h->accuracy||!h->lo||h->hi<h->lo)return 0;
 return support15(kind,v,h->lo,h->hi,cap);
}
static int am9(const Hos15*h){return limit?supports15(0,ams&0xffffff00,h,limit):0;}
static int he9(const Hos15*h){return supports15(1,hkver,h,0);}
static void both9(char*s,const Hos15*h){s_printf(s,"AMS %s    Hekate %s",stat9(am9(h)),stat9(he9(h)));}
int install_ok9(unsigned c,unsigned v,unsigned cap){
 int any=0;
 for(unsigned j=0;j<=nt;j++){
  const Hos15*h=j==nt?&real15:&targets[j].hos;
  if(supports15(c,v,h,cap)==1)any=1;
  else if(component9==4&&(c?he9(h):am9(h))==1)return 0;
 }
 return any;
}
static void hos_line15(char*line,const Hos15*h){
 if(!h->accuracy||!h->lo||h->hi<h->lo){strcpy(line,"HOS 未知");return;}
 unsigned lo=h->lo,hi=h->hi;
 if(lo==hi)s_printf(line,"HOS %d.%d.%d   %s",lo>>24,lo>>16&255,lo>>8&255,h->accuracy==HOS_EXACT?"精确":"估算");
 else s_printf(line,"HOS %d.%d.%d - %d.%d.%d   估算",lo>>24,lo>>16&255,lo>>8&255,hi>>24,hi>>16&255,hi>>8&255);
}

static void scan_extra(void){
 nextra=pos=0;
 DIR dir;FILINFO fi;
 if(f_opendir(&dir,"bootloader/payloads")!=FR_OK)return;
 while(nextra<32&&f_readdir(&dir,&fi)==FR_OK&&fi.fname[0]){
  unsigned n=strlen(fi.fname);
  if(n<5||n>=80||fi.fattrib&AM_DIR||fi.fsize<256||fi.fsize>0x2ff00)continue;
  if(strcasecmp(fi.fname+n-4,".bin"))continue;
  if(!strcasecmp(fi.fname,"NXBoot.bin")||!strcasecmp(fi.fname,"WiFiDownloader.bin"))continue;
  strcpy(extras[nextra++],fi.fname);
 }
 f_closedir(&dir);
}
static lv_res_t update_choice(lv_obj_t*b,const char*t){
 int repair=!strcmp(t,"重装");
 int go=repair||!strcmp(t,"继续");gui_mbox_close(b);
 if(go&&question==1){nx_install=repair?2:1;gui_show(gui_wifi_scan);}
 else if(go){
  lv_label_set_text(msg,"正在恢复备份，请勿断电。");gui_refresh_now();
  int ok=component9==3?self_recover(1):component9?hk_recover(1):nx_recover(1);
  if(ok==1){if(component9==3)switched_gui23=1;gui_show(gui_launcher);}
  else {recovery=-1;lv_label_set_text(msg,"备份不可用或文件已更改，请重启。");}
 }
 return LV_RES_INV;
}
static lv_res_t prompt7(int op){
 if(recovery<0){lv_label_set_text(msg,"请检查 SD 卡并重启。");return LV_RES_OK;}
 if(op==1&&component9==3&&(!on_sd12||rescue_boot23()||switched_gui23)){
  lv_label_set_text(msg,"请先从 SD 卡正常重启 NX Boot，再更新界面。");return LV_RES_OK;
 }
 if(op==1&&!nx_required){lv_label_set_text(msg,"无法识别系统版本，请先检查更新。");return LV_RES_OK;}
 question=op;
 static const char*buttons[]={"\221取消","\221继续",""};
 static const char*install_buttons[]={"\221取消","\221继续","\221重装",""};
 char warning[370];
 if(op!=1)s_printf(warning,"要恢复 %s 的上次备份吗？\n这会替换当前文件。完成后请重启。",apps11[component9]);
 else if(component9==3)strcpy(warning,"更新 NX Boot 测试版？\n只替换界面，保留启动入口。\n完成后请重启。");
 else s_printf(warning,"要联网安装最新的 %s 吗？\n%s\n将先备份，更新时请勿断电。",apps11[component9],component9?"保留启动配置和其他工具。":"将替换同名工具和重启文件。");
 gui_mbox(warning,op==1&&expert11?install_buttons:buttons,update_choice);
 return LV_RES_OK;
}
static lv_res_t automatic(lv_obj_t*b){return prompt7(1);}
static lv_res_t rollback(lv_obj_t*b){return prompt7(2);}
static lv_res_t wifi(lv_obj_t*b){nx_install=0;gui_show(gui_wifi_scan);return LV_RES_OK;}
static lv_res_t confirm(lv_obj_t*b,const char*txt){
 if(!strcmp(txt,"启动")){
  char path[128];
  if(pending==4)s_printf(path,"bootloader/payloads/%s",extras[pos]);
  const char*one=path,*used=NULL;u32 size=0;int err=0;
  u8*data=payload_load(pending==4?&one:hk,pending==4?1:ARRAY_SIZE(hk),&used,&size,&err);
  if(!data){
   g_sd_ok=sd_initialize(false)==0;lv_label_set_text(msg,"找不到启动文件或文件大小异常。");
  }else if(pending!=4&&(size<0x120||memcmp(data+0x118,"ICTC",4))){
   free(data);lv_label_set_text(msg,"无法识别 Hekate 文件，已取消。");
  }else{
   if(pending!=4){
    u8*cfg=data+0x94;
    memset(cfg,0,0x84);cfg[0]=1;cfg[1]=slot[pending];
    if(pending&&(hk_header(data+0x118)!=hkver||(pending==2?!recheck9(cfg):!same_real11(pending)))){
     free(data);lv_label_set_text(msg,"启动目标已改变，已取消。");gui_mbox_close(b);return LV_RES_INV;
    }
   }
   remember_target23();
   gui_dbg_end();gui_clock_fast(false);ram_payload_run(data,size);
  }
 }
 gui_mbox_close(b);return LV_RES_INV;
}
/* One diagnostic feeds both the card and the launch guard. A missing
 * entry, an unknown version and a known incompatibility need different fixes. */
typedef struct { const char *label,*help; } Reason13;
static const Reason13 ok13={"可以启动",NULL};
static const Reason13 noemu13={"未找到虚拟系统","未找到虚拟系统。\n请确认 SD 卡上的 emuMMC 目录，\n或到 Hekate 查看虚拟系统设置。"};
static const Reason13* reason13(unsigned which,const Target*t){
 static const Reason13 recovery13={"需要恢复","请检查 SD 卡并重新启动，\n让启动器完成上次的恢复。"};
 static const Reason13 hk13={"未识别 Hekate","请检查 SD 卡上的 Hekate 文件。\n优先读取 bootloader/update.bin。"};
 static const Reason13 am13={"未识别大气层","无法读取大气层版本。\n请检查 atmosphere/package3，\n或到高级选项里单项安装。"};
 static const Reason13 ini13={"无法读取启动配置","请检查 Hekate 的启动配置文件\nbootloader/hekate_ipl.ini。"};
 static const Reason13 config13bad={"启动配置格式异常","请检查 bootloader/hekate_ipl.ini，\n确认第一个配置节为 [config]。"};
 static const Reason13 sys13={"未匹配真实启动项","请检查 bootloader/hekate_ipl.ini。\n真实系统的自制启动项需指定\natmosphere/package3 和\nemummc_force_disable=1。"};
 static const Reason13 stock13={"未匹配原版启动项","请检查 bootloader/hekate_ipl.ini。\n原版启动项需指定\natmosphere/package3、stock=1\n和 emummc_force_disable=1。"};
 static const Reason13 emu13={"未匹配虚拟启动项","请检查 bootloader/hekate_ipl.ini。\n虚拟系统启动项需指定\natmosphere/package3 和\nemummcforce=1。"};
 static const Reason13 read13={"主机版本读取失败","未能读取主机系统版本。\n请重启或通过 Hekate 检查主机存储。"};
 static const Reason13 target13={"虚拟系统读取失败","请检查虚拟系统文件或分区，\n确认启动路径指向正确的虚拟系统。"};
 static const Reason13 version13={"系统版本未知","尚未识别该系统的版本。\n请先使用一键更新，\n再查看兼容性。"};
 static const Reason13 amOld13={"大气层不兼容","大气层不支持此系统版本。\n请在首页选择一键更新。"};
 static const Reason13 hkOld13={"Hekate 不兼容","Hekate 不支持此系统版本。\n请在首页选择一键更新。"};
 static const Reason13 amUnknown13={"大气层支持待确认","还不能确认大气层支持此系统。\n请先使用一键更新，\n再查看兼容性。"};
 static const Reason13 hkUnknown13={"Hekate 支持待确认","还不能确认 Hekate 支持此系统。\n请先使用一键更新，\n再查看兼容性。"};
 if(recovery<0)return &recovery13;
 if(which==2&&!t)return &noemu13;
 if(!hkver)return &hk13;
 if(!ams||!limit)return &am13;
 if(!config13)return &ini13;
 if(config13!=2)return &config13bad;
 if(t?!t->index:!slot[which])return t?&emu13:which==1?&sys13:&stock13;
 const Hos15*hos=t?&t->hos:&real15;
 if(!hos->lo){
  if(hos->build[0]=='?')return &version13;
  return t?&target13:&read13;
 }
 int a=am9(hos),h=he9(hos);
 if(a<0)return &amOld13;
 if(h<0)return &hkOld13;
 if(a!=1)return &amUnknown13;
 if(h!=1)return &hkUnknown13;
 return &ok13;
}
static lv_res_t dismiss13(lv_obj_t*b,const char*t){
 int fix=!strcmp(t,"查看修复");gui_mbox_close(b);
 if(fix)gui_show(diagnose_page23);
 return LV_RES_INV;
}
static lv_res_t explain13(const Reason13*r){
 static const char*buttons[]={"\221返回","\221查看修复",""};
 gui_mbox(r->help,buttons,dismiss13);return LV_RES_OK;
}
static lv_res_t ask(lv_obj_t*b){
 for(pending=0;pending<5;pending++)if(actions[pending]==b)break;
 if(recovery<0&&pending!=0){lv_label_set_text(msg,"需要恢复备份，请重启。");return LV_RES_OK;}
 if(pending>=5)return LV_RES_OK;
 if(pending==1||pending==3){
  const Reason13*r=reason13(pending,NULL);
  if(r->help)return explain13(r);
 }
 static const char*buttons[]={"\221取消","\221启动",""};
 char text[320];
 s_printf(text,"确定启动%s吗？\n%s",names[pending],pending==4?extras[pos]:pending?picked[pending]:"");
 if(pending==2)s_printf(text,"启动虚拟系统 %s 吗？\n%s",targets[choice].path+7,targets[choice].label);
 if(pending==1)s_printf(text,"在真实系统中运行自制软件？\n会直接使用主机存储。\n%s",picked[1]);
 if(pending>=1&&pending<=3){
  char version[80];hos_line15(version,pending==2?&targets[choice].hos:&real15);
  strcat(text,"\n");strcat(text,version);
 }
 for(char *q=text;*q;q++)if(*q=='#')*q='_';
 gui_mbox(text,buttons,confirm);return LV_RES_OK;
}
#define DIM8 LV_COLOR_HEX(0xBAC4D0)
#define MINT8 LV_COLOR_HEX(0x59EAC5)
#define BLUE8 LV_COLOR_HEX(0x87BBFF)
#define GOLD8 LV_COLOR_HEX(0xFFCA80)
static lv_style_t card8,press8,tool8;
static lv_obj_t *page8(const char *title,int home){
 lv_obj_t*w=gui_named_window(title,home?ICON_SLIDERS "  高级选项":ICON_LEFT "  返回");
 if(!home)gui_set_back(gui_launcher);
 gui_box_style(&card8,LV_COLOR_HEX(0x343D46),LV_COLOR_HEX(0x48545E),14,1);
 gui_box_style(&tool8,LV_COLOR_HEX(0x37393D),LV_COLOR_HEX(0x51545A),12,1);
 gui_box_style(&press8,LV_COLOR_HEX(0x21574E),GUI_COL_ACCENT,12,3);
 memset(actions,0,sizeof actions);
 return w;
}
static lv_obj_t*txt8(lv_obj_t*p,const lv_font_t*f,lv_color_t c,const char*t,int x,int y){
 lv_obj_t*l=gui_label(p,f,c,t);
 if(x<0)lv_obj_align(l,NULL,LV_ALIGN_IN_TOP_MID,0,y);
 else lv_obj_set_pos(l,x,y);
 return l;
}
static lv_obj_t*key8(lv_obj_t*w,int x,int y,int width,int h,lv_action_t fn){
 lv_obj_t*b=lv_btn_create(w,NULL);
 lv_btn_set_layout(b,LV_LAYOUT_OFF);
 lv_obj_set_size(b,width,h);lv_obj_set_pos(b,x,y);
 lv_btn_set_style(b,LV_BTN_STYLE_REL,h>150?&card8:&tool8);
 lv_btn_set_style(b,LV_BTN_STYLE_PR,&press8);
 lv_btn_set_action(b,LV_BTN_ACTION_CLICK,fn);lv_group_add_obj(gui_group(),b);
 return b;
}
static lv_obj_t*tile8(lv_obj_t*w,unsigned i,const char*ic,const char*name,const char*sub,const char*version,const char*state,lv_color_t color,lv_action_t fn){
 lv_obj_t*b=key8(w,52+400*i,158,376,284,fn);
 txt8(b,&gui_icons_100,color,ic,-1,10);
 txt8(b,&gui_font_30,GUI_COL_TEXT,name,-1,version?113:140);
 txt8(b,&gui_font_20,DIM8,sub,-1,version?157:189);
 if(version)txt8(b,&gui_font_20,GUI_COL_TEXT,version,-1,193);
 txt8(b,&gui_font_20,color,state,-1,236);
 return b;
}
static void heading8(lv_obj_t*w,const char*t,const char*detail){
 txt8(w,&gui_font_30,GUI_COL_TEXT,t,52,91);
 lv_obj_t*l=txt8(w,&gui_font_20,DIM8,detail,0,0);
 lv_obj_align(l,NULL,LV_ALIGN_IN_TOP_RIGHT,-52,98);
}
static void footer8(lv_obj_t*w,const char*text){
 msg=txt8(w,&gui_font_20,recovery<0?GOLD8:DIM8,recovery<0?"请检查 SD 卡并重新启动。":text,52,594);
}
static unsigned first8;
static lv_obj_t*rows8[5];
static void files8(void);
static lv_res_t move8(lv_obj_t*b){
 if(b==actions[1]&&first8>=5)first8-=5;
 else if(b==actions[2]&&first8+5<nextra)first8+=5;
 else return LV_RES_OK;
 gui_show(files8);return LV_RES_INV;
}
static lv_res_t pick8(lv_obj_t*b){
 for(unsigned i=0;i<5&&first8+i<nextra;i++)if(rows8[i]==b){
  pos=first8+i;actions[4]=b;return ask(b);
 }
 return LV_RES_OK;
}
static void files8(void){
 lv_obj_t*w=page8("其他启动工具",0);gui_set_back(advanced11);char line[100];
 s_printf(line,"共 %d 个文件    第 %d / %d 页",nextra,first8/5+1,nextra?(nextra+4)/5:1);
 heading8(w,"SD:/bootloader/payloads",line);
 for(unsigned i=0;i<5&&first8+i<nextra;i++){
  lv_obj_t*b=rows8[i]=key8(w,52,150+i*81,1176,70,pick8);
  txt8(b,&gui_icons_20,MINT8,ICON_PLAY,26,25);
  const char*n=extras[first8+i];
  if(strlen(n)>48){memcpy(line,n,40);strcpy(line+40,"... .bin");n=line;}
  lv_obj_t*l=txt8(b,&gui_font_20,GUI_COL_TEXT,"",75,22);
  lv_label_set_recolor(l,false);lv_label_set_text(l,n);
  txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,1122,25);
 }
 if(nextra)lv_group_focus_obj(rows8[0]);
 else txt8(w,&gui_font_25,DIM8,"未找到可用的 .bin 文件。",-1,300);
 footer8(w,"只运行来自可信来源的文件。");
 if(first8){actions[1]=key8(w,844,574,180,62,move8);txt8(actions[1],&gui_font_20,GUI_COL_TEXT,"上一页",-1,17);}
 if(first8+5<nextra){actions[2]=key8(w,1048,574,180,62,move8);txt8(actions[2],&gui_font_20,GUI_COL_TEXT,"下一页",-1,17);}
}
static lv_res_t files_open8(lv_obj_t*b){first8=0;gui_show(files8);return LV_RES_INV;}
static lv_res_t unavailable8(lv_obj_t*b){
 lv_label_set_text(msg,"未找到备份。");return LV_RES_OK;
}
static int recover_all(void){
 int b=batch_recover23(0);if(b<0)return -1;
 int r=repair_recover23();if(r<0)return -1;
 int a=nx_recover(0),h=hk_recover(0),x=self_recover(0);
 return a<0||h<0||x<0?-1:b||r||a||h||x;
}
static void read_versions(void){
 recovery=-1;nx_required=nx_installed=nx_install=0;hkver=nt=ams=limit=0;
 memset(slot,0,sizeof slot);config13=0;
 nextra=pos=0;memset(&real15,0,sizeof real15);
 if(!g_sd_ok||sd_mount())return;
 migrate14();
 extern void recover_time13(void);recover_time13();
 recovery=recover_all();db_load9();load10();hkver=hk_scan();package();
 u8 head[28];
 on_sd12=0;
 if(!rescue_boot23()&&!switched_gui23&&read_at(legacy_gui14()?"nxwifi/gui.bin":"nxboot/gui.bin",0,head,sizeof head)&&
    !memcmp(head+4,"HWGU",4)&&!memcmp(head+16,"NX14NX23",8)&&get32le(head+24)==SELFVER)
   on_sd12=SELFVER;
 sysver(&real15);enumerate9();entries();scan_extra();
 if(real15.lo)nx_required=1;
 for(unsigned i=0;i<nt;i++)if(targets[i].hos.lo)nx_required=1;
 if(component9==3)nx_required=1;
 nx_installed=component9==3?on_sd12:component9==1?hkver:ams&0xffffff00;
}
int refresh12(void){
 unsigned install=nx_install;
 read_versions();nx_install=install;
 return recovery==0;
}
static lv_obj_t *emurows[5];
static unsigned page9;
static int detail11;
static void show_targets(void);
static lv_res_t switchpage9(lv_obj_t*b){
 if(b==actions[1]&&page9>=5)page9-=5;
 else if(b==actions[3]&&page9+5<nt)page9+=5;
 else return LV_RES_OK;
 gui_show(show_targets);return LV_RES_INV;
}
static lv_res_t pick9(lv_obj_t*b){
 for(unsigned i=0;i<5&&page9+i<nt;i++)if(emurows[i]==b){
  choice=page9+i;Target*t=&targets[choice];
  if(detail11){
   char note[200];s_printf(note,"%s    %s",t->path,t->index?t->label:"缺少启动项");
   for(char*q=note;*q;q++)if(*q=='#')*q='_';
   lv_label_set_text(msg,note);return LV_RES_OK;
  }
  const Reason13*r=reason13(2,t);
  if(r->help)return explain13(r);
  actions[2]=b;slot[2]=t->index;strcpy(picked[2],t->label);return ask(b);
 }
 return LV_RES_OK;
}
static void show_targets(void){
 lv_obj_t*w=page8("虚拟系统",0);char line[140];
 s_printf(line,"第 %d / %d 页",page9/5+1,nt?(nt+4)/5:1);
 if(detail11)gui_set_back(advanced11);
 heading8(w,detail11?"各虚拟系统的兼容性":"选择要启动的虚拟系统",line);
 for(unsigned i=0;i<5&&page9+i<nt;i++){
  Target*t=&targets[page9+i];lv_obj_t*b=emurows[i]=key8(w,52,150+i*81,1176,70,pick9);
  char name[24]={0};memcpy(name,t->path+7,14);if(strlen(t->path+7)>14)strcpy(name+11,"...");
  txt8(b,&gui_font_20,GUI_COL_TEXT,name,20,22);
  txt8(b,&gui_font_20,DIM8,t->media==MEDIA_RAW?"分区":t->media==MEDIA_FILE?"文件":"异常",257,22);
  hos_line15(line,&t->hos);
  txt8(b,&gui_font_20,t->hos.lo?GUI_COL_TEXT:GOLD8,line,347,22);
  int a=am9(&t->hos),h=he9(&t->hos);
  const Reason13*r=reason13(2,t);
  if(detail11){
   both9(line,&t->hos);
   txt8(b,&gui_font_20,a==1&&h==1?MINT8:GOLD8,line,778,22);
  }else txt8(b,&gui_font_20,r->help?GOLD8:MINT8,r->label,810,22);
  txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,1122,23);
 }
 if(nt){for(unsigned j=0;j<5&&page9+j<nt;j++){Target*t=&targets[page9+j];if(!reason13(2,t)->help){lv_group_focus_obj(emurows[j]);break;}}}
 else txt8(w,&gui_font_25,DIM8,"没有找到虚拟系统，请检查 SD 卡。",-1,297);
 footer8(w,detail11?"问号表示兼容性未知。点击查看启动项。":"估算来自 BOOT0。只有整个版本范围受支持时才可启动。");
 if(page9){actions[1]=key8(w,844,574,180,62,switchpage9);txt8(actions[1],&gui_font_20,GUI_COL_TEXT,"上一页",-1,17);}
 if(page9+5<nt){actions[3]=key8(w,1048,574,180,62,switchpage9);txt8(actions[3],&gui_font_20,GUI_COL_TEXT,"下一页",-1,17);}
}
static lv_res_t detail_page11(lv_obj_t*b){detail11=1;page9=0;gui_show(show_targets);return LV_RES_INV;}
static lv_res_t select9(lv_obj_t*b){detail11=0;page9=0;gui_show(show_targets);return LV_RES_INV;}

static lv_res_t hw11(lv_obj_t*b){gui_show(gui_home);return LV_RES_INV;}
unsigned batch_start23,batch_elapsed23;
static lv_res_t basic11(lv_obj_t*b){
 if(recovery<0){lv_label_set_text(msg,"请检查 SD 卡并重启。");return LV_RES_OK;}
 batch_start23=get_tmr_ms();batch_elapsed23=0;
 expert11=0;component9=4;nx_install=1;
 gui_show(gui_wifi_scan);return LV_RES_INV;
}
static lv_res_t manage11(lv_obj_t*b){expert11=1;gui_show(gui_updates);return LV_RES_INV;}
static lv_res_t check11(lv_obj_t*b){
 if(recovery<0){lv_label_set_text(msg,"请检查 SD 卡并重启。");return LV_RES_OK;}
 component9=2;nx_install=0;gui_show(gui_wifi_scan);return LV_RES_INV;
}
void gui_sources14(void);
void connect_only23(int force_scan){
 setup_wifi23=force_scan?2:1;expert11=0;component9=2;nx_install=0;
 gui_show(gui_wifi_scan);
}
void wifi_back11(void){
 if(setup_wifi23){int add=setup_wifi23==2;setup_wifi23=0;if(add)gui_network13();else welcome23();return;}
 if(setup_run23){welcome23();return;}
 if(component9==5){gui_sources14();return;}
 if(component9==4||!expert11)gui_launcher();
 else if(component9==2)gui_updates();
 else component_page9();
}
unsigned installed11(unsigned i){
 return i==0?(ams&0xffffff00):i==1?hkver:i==2?revision9():on_sd12;
}
static lv_res_t app11(lv_obj_t*b){
 unsigned i=0;while(i<4&&actions[i]!=b)i++;
 if(i>=4)return LV_RES_OK;
 if(i==2)return check11(b);
 component9=i;gui_show(component_page9);return LV_RES_INV;
}
static void format11(char*out,unsigned v){
 if(v)s_printf(out,"%d.%d.%d",v>>24,v>>16&255,v>>8&255);
 else strcpy(out,"未检测到");
}
static lv_obj_t*row11(lv_obj_t*w,int x,int y,int width,const char*icon,const char*label,
 const char*detail,lv_color_t color,lv_action_t fn){
 lv_obj_t*b=key8(w,x,y,width,108,fn);
 txt8(b,&gui_icons_30,color,icon,28,38);
 txt8(b,&gui_font_25,GUI_COL_TEXT,label,89,detail?19:37);
 if(detail)txt8(b,&gui_font_20,DIM8,detail,89,62);
 txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,width-49,42);
 return b;
}
void gui_updates(void){
 lv_obj_t*w=page8("单项更新",0);
 expert11=1;component9=0;read_versions();
 gui_set_back(advanced11);
 heading8(w,"选择要更新的项目","");
 const char*icons[]={ICON_GAMEPAD,ICON_COGS,ICON_SHIELD,ICON_CHIP};
 for(unsigned i=0;i<4;i++){
  unsigned local=installed11(i),next=latest10(i);
  lv_color_t color=next>local?MINT8:BLUE8;
  lv_obj_t*b=actions[i]=key8(w,52+600*(i%2),155+203*(i/2),576,180,app11);
  txt8(b,&gui_icons_30,color,icons[i],28,27);
  txt8(b,&gui_font_25,GUI_COL_TEXT,apps11[i],89,26);
  txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,527,78);
  if(i==2){
   txt8(b,&gui_font_20,DIM8,"联网检查并更新兼容性数据",89,76);
   txt8(b,&gui_font_20,color,"更新后可离线使用",89,119);
  }else{
   char line[128],version[38];format11(version,local);
   if(local)s_printf(line,"已安装   %s",version);
   else strcpy(line,version);
   txt8(b,&gui_font_20,DIM8,line,89,76);
   if(next>local&&local){
    format11(version,next);s_printf(line,"上次检查可更新至 %s",version);
   }else strcpy(line,local?"下载、重装或恢复备份":"下载或安装");
   txt8(b,&gui_font_20,color,line,89,119);
  }
 }
 footer8(w,"更新时请勿断电或拔卡。安装完成后请重启启动器。");
 lv_group_focus_obj(actions[0]);
}
void component_page9(void){
 lv_obj_t*w=page8(apps11[component9],0);char line[150],v[40];
 gui_set_back(gui_updates);read_versions();format11(v,nx_installed);
 s_printf(line,"当前版本   %s",v);
 heading8(w,component9==3?"测试版":"正式版",line);
 lv_obj_t*first=tile8(w,0,ICON_WIFI,"仅下载","保存到 SD 卡",NULL,"不安装",BLUE8,wifi);
 tile8(w,1,ICON_REFRESH,"更新或重装","安装前自动备份",NULL,component9==3?"验证签名":"先检查兼容性",MINT8,automatic);
 FILINFO log;
 const char *marker=component9==3?(legacy_gui14()?"nxwifi/restoreX.dat":"nxboot/restoreX.dat"):
                     component9?"nxboot/restoreH.dat":"nxboot/restore7.dat";
 int backup=recovery>=0&&f_stat(marker,&log)==FR_OK;
 if(!backup&&recovery>=0&&component9!=3&&state14(marker)==0)
     backup=f_stat(component9?"nxwifi/restoreH.dat":"nxwifi/restore7.dat",&log)==FR_OK;
 tile8(w,2,ICON_SHIELD,"回滚","恢复更新前的文件",NULL,backup?"已有备份":"暂无备份",backup?GOLD8:DIM8,backup?rollback:unavailable8);
 txt8(w,&gui_font_20,DIM8,component9==3?"仅更新界面。启动时按住音量加键可尝试载入备份。":component9?"更新 Hekate 和 Nyx，保留启动配置和其他工具。":"会替换系统组件和同名工具，请先备份自定义文件。",52,495);
 footer8(w,"更新时请保持供电。安装完成后请重启启动器。");
 lv_group_focus_obj(first);
}
void advanced_back13(void){advanced11();}
static lv_res_t network13(lv_obj_t*b){
 (void)b;gui_show(gui_network13);return LV_RES_INV;
}
static lv_obj_t*tool23(lv_obj_t*w,int col,int row,const char*ic,const char*title,const char*note,lv_color_t color,lv_action_t fn){
 lv_obj_t*b=key8(w,52+col*600,143+row*89,576,80,fn);
 txt8(b,&gui_icons_30,color,ic,23,25);
 txt8(b,&gui_font_25,GUI_COL_TEXT,title,78,23);
 txt8(b,&gui_font_20,DIM8,note,282,27);
 txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,524,27);
 return b;
}
static void advanced11(void){
 int from_setup=setup_run23==SETUP_MANUAL23;
 setup_run23=SETUP_NONE23;setup_wifi23=0;
 lv_obj_t*w=page8("高级选项",0);component9=0;expert11=1;read_versions();
 char av[38],hv[38],v[196];format11(av,ams);format11(hv,hkver);
 s_printf(v,"AMS %s    /    Hekate %s",av,hv);
 heading8(w,"启动与维护",v);
 actions[0]=tool23(w,0,0,ICON_COGS,"Hekate","进入引导菜单",MINT8,ask);
 tool23(w,1,0,ICON_WIFI,"网络与时间","Wi-Fi、时区和下载源",BLUE8,network13);
 tool23(w,0,1,ICON_PLAY,"启动设置","默认系统和更新提醒",MINT8,open_settings23);
 tool23(w,1,1,ICON_REFRESH,"单项更新","安装、重装或回滚",BLUE8,manage11);
 tool23(w,0,2,ICON_LIST,"其他启动工具","运行 SD 卡上的工具",MINT8,files_open8);
 tool23(w,1,2,ICON_WRENCH,"诊断与修复","启动检查和无线诊断",GOLD8,diagnose23);
 tool23(w,0,3,ICON_SDCARD,"虚拟系统详情","查看各系统兼容性",MINT8,detail_page11);
 tool23(w,1,3,ICON_SHIELD,"整批恢复","撤销上次一键更新",GOLD8,restore23);
 lv_obj_t*wizard=tool23(w,0,4,ICON_HOME,"设置向导","重新进行初始设置",BLUE8,welcome_open23);
 tool23(w,1,4,ICON_INFO,"设备与存储","硬件检测和清理",BLUE8,device23);
 char status[64],hos[80];both9(status,&real15);hos_line15(hos,&real15);
 s_printf(v,"主机   %s    /    %s",hos,status);footer8(w,v);
 lv_group_focus_obj(from_setup?wizard:actions[0]);
}
static lv_res_t emu11(lv_obj_t*b){
 detail11=0;
 if(!nt)return explain13(reason13(2,NULL));
 if(nt==1){emurows[0]=b;page9=0;return pick9(b);}
 return select9(b);
}
#include "start23.h"
void gui_launcher(void){
 if(first23){
  first23=0;expert11=0;component9=0;read_versions();
  int status=preferences23();bad_settings23=status<0;
  if(!status&&!recovery&&on_sd12==SELFVER&&!rescue_boot23()){setup_run23=SETUP_FIRST23;welcome23();return;}
  if(status>0&&prefs23.seconds&&!recovery&&primary_boot23()&&on_sd12==SELFVER){
   unsigned index;
   if(resolve23(preferred23(),&index)){choice=index;startup23();return;}
  }
 }else{expert11=0;component9=0;read_versions();}
 setup_run23=SETUP_NONE23;setup_wifi23=0;
 lv_obj_t*w=page8("NX Boot    /    0.23.3",1);
 gui_set_back(advanced11);
 unsigned def=0;
 const Destination23*d=preferred23();
 int valid=resolve23(d,&def);
 char target[128]={0};
 if(valid){
  char short_name[23]={0};
  if(d->kind==2){memcpy(short_name,d->path+7,19);if(strlen(d->path+7)>19)strcpy(short_name+19,"...");}
  s_printf(target,"默认    %s  %s",names[d->kind],short_name);
 }
 else if(d->kind)strcpy(target,"默认目标有变化，请重新选择");
 for(char*q=target;*q;q++)if(*q=='#')*q='_';
 heading8(w,"选择要进入的系统",target);
 const Reason13*sys=reason13(1,NULL),*stock=reason13(3,NULL);
 const Reason13*emu=reason13(2,nt?&targets[0]:NULL);
 unsigned count=0;

 for(unsigned j=0;j<nt;j++){
  const Reason13*r=reason13(2,&targets[j]);
  if(!r->help)count++;

 }
 char line[96];
 char sysline[80],emuline[80];hos_line15(sysline,&real15);
 if(nt==1)hos_line15(emuline,&targets[0].hos);
 else if(nt>1)s_printf(emuline,"共 %d 个，点此选择系统",nt);
 else strcpy(emuline,"HOS 未知");
 if(nt>1)s_printf(line,"%d 个可以启动",count);
 else strcpy(line,emu->label);
 actions[2]=tile8(w,0,ICON_SDCARD,"虚拟系统","使用 SD 卡上的独立系统",emuline,line,count?MINT8:GOLD8,emu11);
 actions[1]=tile8(w,1,ICON_CHIP,"真实系统","在主机存储上运行自制软件",sysline,sys->label,sys->help?GOLD8:MINT8,ask);
 actions[3]=tile8(w,2,ICON_SHIELD,"原版系统","使用主机内置的官方系统",sysline,stock->label,stock->help?GOLD8:BLUE8,ask);
 lv_obj_t*check=row11(w,52,463,1176,ICON_WIFI,"一键更新","自动检查并更新 SD 卡上的软件，不升级主机系统",MINT8,basic11);
 footer8(w,bad_settings23?"启动偏好已暂停，请到高级选项检查启动设置。":settings_error23?"启动设置未保存，请检查 SD 卡。":rescue_boot23()?"当前为救援模式，自动启动与后台检查已暂停。":!primary_boot23()?"请同时更新 NXBoot.bin，才能启用自动启动和后台检查。":recovery>0?"已恢复上次备份，请重新检查启动项。":!count||sys->help||stock->help?"点按黄色图标可查看原因和处理方法。":"");
 lv_group_focus_obj(valid?actions[d->kind]:count?actions[2]:stock->help?check:actions[3]);
 if(!recovery&&primary_boot23()&&on_sd12==SELFVER)reminder23(check);
}

extern int network_info13(char*,int*,int*,char*);
extern int network_save13(int,int),network_forget13(void);
static lv_obj_t*tzbtn13[6],*zoneLabel13,*autoLabel13,*autoKey13;
static int settingZone13,disable13,has13;
static void render_zone13(void){
 char s[110];
 if(settingZone13==2000)strcpy(s,"自动识别现有时区");
 else if(settingZone13==2001)strcpy(s,"不同步 Hekate");
 else{
  int n=settingZone13<0?-settingZone13:settingZone13;
  s_printf(s,"UTC %s%02d:%02d",settingZone13<0?"-":"+",n/60,n%60);
 }
 lv_label_set_text(zoneLabel13,s);
 lv_label_set_text(autoLabel13,disable13?"已关闭":"已开启");
}
static lv_res_t change13(lv_obj_t*b){
 int zone=settingZone13,off=disable13;
 if(b==autoKey13)off=!off;
 else if(b==tzbtn13[0])zone=2000;
 else if(b==tzbtn13[1])zone=480;
 else if(b==tzbtn13[5])zone=2001;
 else{
  if(zone>=2000)zone=0;
  zone+=b==tzbtn13[2]?-60:b==tzbtn13[3]?60:15;
  if(zone>840||zone< -720)return LV_RES_OK;
 }
 if(!network_save13(off,zone)){lv_label_set_text(msg,"设置未保存，请检查 SD 卡。");return LV_RES_OK;}
 disable13=off;settingZone13=zone;render_zone13();
 lv_label_set_text(msg,"设置已保存，下次联网时生效。");
 return LV_RES_OK;
}
#include "networks23_ui.h"
static lv_res_t sources14(lv_obj_t*b){(void)b;gui_show(gui_sources14);return LV_RES_INV;}
static void duration16(lv_obj_t*w,int col,int row,const char*name,unsigned ms,int valid){
 int x=col?688:52,y=row<5?224+row*56:148;
 char value[32];
 if(valid)s_printf(value,"%d ms",ms);
 else strcpy(value,"--");
 txt8(w,row<5?&gui_font_20:&gui_font_25,row<5?DIM8:GUI_COL_TEXT,name,x,y);
 txt8(w,row<5?&gui_font_20:&gui_font_25,valid?(row<5?GUI_COL_TEXT:MINT8):DIM8,value,x+352,y);
}
static void timings16(void){
 const wifi_timing16_t*d=&last_wifi16;
 lv_obj_t*w=page8("Wi-Fi 连接详情",0);
 gui_set_back(gui_network13);
 if(!d->available){
  heading8(w,"尚无连接记录","");
  txt8(w,&gui_font_25,DIM8,"在首页使用「一键更新」后，可在这里查看本次开机的连接时间。",52,174);
  footer8(w,"连接详情只在本次开机时保留。");
  return;
 }
 const char*path=d->switches?"已尝试备用网络":d->retried?"已使用兼容重试":d->fallback?"已切换到常规连接":d->directed?"优先使用上次信道":
                  d->automatic?"自动连接":"手动连接";
 char note[132];
 s_printf(note,"%s    /    连接重试 %d 次    /    更新检查重试 %d 次",path,d->retried,d->catalog_retries);
 heading8(w,"上次连接",note);
 gui_divider(w,640,148,355);
 duration16(w,0,5,"获取地址总用时",d->ip_ms,d->has_ip);
 duration16(w,1,5,"验证更新信息总用时",d->ready_ms,d->verified);
 duration16(w,0,0,"无线启动",d->radio,d->radio||d->linked);
 duration16(w,0,1,"关联网络",d->join,d->join||d->linked);
 duration16(w,0,2,"网络认证",d->auth,d->auth||d->keyed);
 duration16(w,0,3,"DHCP 获取地址",d->dhcp,d->has_ip||d->dhcp);
 duration16(w,0,4,"网关响应",d->gateway,d->gateway||d->synced);
 duration16(w,1,0,d->ntp_disabled?"NTP 已关闭":d->synced==2?"NTP 对时":"NTP 尝试",d->ntp,!d->ntp_disabled&&d->synced>=2);
 duration16(w,1,1,"DNS 等待",d->dns,d->steps&1);
 duration16(w,1,2,"TCP 连接",d->tcp,d->steps&2);
 duration16(w,1,3,"TLS 验证",d->tls,d->steps&4);
 duration16(w,1,4,"更新检查",d->catalog,d->catalog||d->verified);
 char elapsed[142];
 if(batch_elapsed23)s_printf(elapsed,"一键更新    从点按到显示结果共 %d.%d 秒，含操作等待。",batch_elapsed23/1000,(batch_elapsed23%1000)/100);
 else strcpy(elapsed,"总用时从开始连接算起，含重试。各项用时只显示最后一次连接。");
 txt8(w,&gui_font_20,DIM8,elapsed,52,533);
 if(d->issue||d->first_issue){
  static const char*stage[]={"已获取地址","无线启动失败","关联失败","认证失败","发送失败",
          "未收到 DHCP OFFER","未收到 DHCP ACK","连接中断","网关或 DNS 不可用"};
  char line[196];
  const char*last=d->issue?stage[d->issue]:d->has_ip?stage[0]:"未完成";
  if(d->retried&&!d->switches)s_printf(line,"首次    %s     /     兼容重试    %s     /     发送失败 %d 次",stage[d->first_issue],last,d->tx_errors);
  else s_printf(line,"%s     /     发送失败 %d 次",last,d->tx_errors);
  footer8(w,line);
 }else footer8(w,"更新检查已含 DNS、TCP 和 TLS 时间。DNS 可与对时同时进行。");
}
static lv_res_t show_timings16(lv_obj_t*b){(void)b;gui_show(timings16);return LV_RES_INV;}
void gui_network13(void){
 lv_obj_t*w=page8("网络与时间",0);gui_set_back(advanced_back13);
 gui_win_btn(w,ICON_SDCARD " 下载源",sources14);
 gui_win_btn(w,ICON_WIFI " 连接详情",show_timings16);
 char ssid[70],time[128];
 has13=network_info13(ssid,&disable13,&settingZone13,time);
 heading8(w,"Wi-Fi",has13>0?"已保存网络":has13<0?"连接信息不可用":"尚未记住网络");
 autoKey13=key8(w,52,148,576,112,change13);
 txt8(autoKey13,&gui_font_25,GUI_COL_TEXT,"自动连接",28,19);
 autoLabel13=txt8(autoKey13,&gui_font_20,MINT8,"",438,21);
 txt8(autoKey13,&gui_font_20,DIM8,"进入更新页面时连接，离线启动不受影响",28,66);
 lv_obj_t*r=key8(w,652,148,576,112,eraseAsk13);
 txt8(r,&gui_font_25,GUI_COL_TEXT,"管理网络",28,19);
 txt8(r,&gui_font_20,has13<0?GOLD8:DIM8,has13>0?ssid:has13<0?"清除当前 SD 卡上的连接信息":"添加或移除网络",28,66);
 txt8(w,&gui_font_30,GUI_COL_TEXT,"Hekate 时间同步",52,306);
 zoneLabel13=txt8(w,&gui_font_25,MINT8,"",404,308);
 render_zone13();
 txt8(w,&gui_font_20,DIM8,time,52,360);
 const char*opts[]={"自动","东八区","- 1 小时","+ 1 小时","+ 15 分钟","不同步"};
 for(unsigned i=0;i<6;i++){
  tzbtn13[i]=key8(w,52+i*198,417,186,74,change13);
  txt8(tzbtn13[i],&gui_font_20,i<2?BLUE8:GUI_COL_TEXT,opts[i],-1,24);
 }
 txt8(w,&gui_font_20,DIM8,"联网校时后只更新已有的 Nyx 配置，保留夏令时设置。无法确定时区时，请手动选择。",52,528);
 footer8(w,"NX Boot 单独保存校时结果，不修改主机硬件时钟。");
 lv_group_focus_obj(autoKey13);
}


extern int source_info14(char*,int*,int*);
extern int set_source14(int,const char*,int,int);
extern void edit_url14(lv_obj_t*,const char*);
static char prefix14[192];
static int active14,fallback14,valid14;
static lv_res_t pick14(lv_obj_t*b){
 if(!valid14){lv_label_set_text(msg,"请先检查 SD:/nxboot/config.ini，原文件已保留。");return LV_RES_OK;}
 if(b==actions[3]||(b==actions[1]&&!*prefix14)){
  edit_url14(b,prefix14);return LV_RES_OK;
 }
 if(b==actions[4]){
  if(!*prefix14){lv_label_set_text(msg,"请先填写自定义地址。");return LV_RES_OK;}
  component9=5;expert11=0;nx_install=0;gui_show(gui_wifi_scan);return LV_RES_INV;
 }
 int n=b==actions[0]?0:b==actions[1]?1:2;
 if(!set_source14(n,NULL,0,0)){lv_label_set_text(msg,"设置未保存，请检查 SD 卡。");return LV_RES_OK;}
 gui_show(gui_sources14);return LV_RES_INV;
}
void gui_sources14(void){
 lv_obj_t*w=page8("下载源",0);gui_set_back(gui_network13);
 component9=0;expert11=1;
 valid14=source_info14(prefix14,&active14,&fallback14);
 heading8(w,"选择下载源",valid14?(active14?"正在使用自定义源":"正在使用 GitHub"):"配置文件不可用");
 actions[0]=row11(w,52,152,576,ICON_SHIELD,"GitHub",active14?"GitHub Releases":"已选择    /    GitHub Releases",active14?DIM8:MINT8,pick14);
 actions[1]=row11(w,652,152,576,ICON_COGS,"自定义源",active14?"已选择    /    HTTPS":"使用自己的服务器",active14?MINT8:DIM8,pick14);
 actions[3]=row11(w,52,285,1176,ICON_SDCARD,"自定义地址",NULL,BLUE8,pick14);
 lv_obj_t*label=lv_obj_get_child(actions[3],lv_obj_get_child(actions[3],NULL));
 lv_obj_set_y(label,19);
 lv_obj_t*url=txt8(actions[3],&gui_font_20,DIM8,*prefix14?prefix14:"点按填写 HTTPS 地址，保存后自动启用",89,62);
 lv_label_set_long_mode(url,LV_LABEL_LONG_DOT);lv_obj_set_size(url,980,30);
 actions[2]=row11(w,52,418,576,ICON_REFRESH,"失败时使用 GitHub",fallback14?"已开启    /    仅对自定义源生效":"已关闭",fallback14?MINT8:DIM8,pick14);
 actions[4]=row11(w,652,418,576,ICON_WIFI,"测试自定义源","验证签名清单，不安装更新",BLUE8,pick14);
 footer8(w,valid14?"私人令牌请在 SD:/nxboot/config.ini 设置。修改地址会清除旧令牌。":"请检查 SD:/nxboot/config.ini，原文件已保留。");
 lv_group_focus_obj(actions[active14?1:0]);
}

#include "pages23.h"
#include "maintenance23.h"
#include "repair23.h"
