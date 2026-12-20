#include "gui.h"
#include "../ui_menu.h"
#include <utils/ini.h>
#include <storage/sd.h>
#include <storage/emmc.h>
#include <utils/util.h>
extern void gui_launcher(void);
unsigned nx_install,nx_required,nx_installed;
extern int nx_recover(int);
static int recovery,question;
unsigned component9;
extern int self_recover(int);
extern unsigned latest10(unsigned);
extern void load10(void);
#define SELFVER 0x000a0000u
extern void db_load9(void);
extern unsigned range9(const unsigned char*,unsigned*),revision9(void);
extern int support9(unsigned,unsigned,unsigned,unsigned),hk_recover(int);
void component_page9(void);
static const char *names[]={"Hekate menu","sysMMC CFW","emuMMC CFW","Stock sysMMC","Payload"};
static const char *hk[]={"bootloader/update.bin","bootloader/payloads/hekate.bin","hekate.bin"};
static lv_obj_t *msg,*actions[5];
static char extras[32][96],picked[5][48];
static unsigned nextra,pos,slot[5],pending,limit,ams;
static const char *block[5];
static unsigned get32le(const u8*b){return b[0]|b[1]<<8|b[2]<<16|(u32)b[3]<<24;}
static int read_at(const char*path,u32 off,void*b,u32 len){
 FIL f;UINT n=0;
 if(f_open(&f,path,FA_READ)!=FR_OK)return 0;
 int ok=f_lseek(&f,off)==FR_OK&&f_read(&f,b,len,&n)==FR_OK&&n==len;
 f_close(&f);return ok;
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
static unsigned identify(char*out){
 unsigned hi=0,lo=range9(sector+16,&hi);
 if(!lo)lo=range9(sector+0x180,&hi);
 if(!lo)strcpy(out,"Unknown build");
 else if(lo==hi)s_printf(out,"%d.%d.%d",lo>>24,(lo>>16)&255,(lo>>8)&255);
 else s_printf(out,"%d.%d.%d - %d.%d.%d",lo>>24,(lo>>16)&255,(lo>>8)&255,hi>>24,(hi>>16)&255,(hi>>8)&255);
 return lo;
}
static unsigned sysver(char*out){
 strcpy(out,"Unavailable");
 if(!g_emmc_ok||sdmmc_storage_set_mmc_partition(&emmc_storage,1))return 0;
 int e=sdmmc_storage_read(&emmc_storage,0x800,1,sector);
 if(sdmmc_storage_set_mmc_partition(&emmc_storage,0)||e)return 0;
 return identify(out);
}
#define MAXEMU 24
typedef struct {char path[56],range[44],label[48],id[8];unsigned base,lo,index,exact;} Target;
static Target targets[MAXEMU];
static unsigned nt,choice,real9,hkver;
static char realtext[64];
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
 t->lo=t->base=0;strcpy(t->range,"Unknown");
 s_printf(p,"%s/raw_based",t->path);
 FRESULT r=f_stat(p,&fi);
 if(r==FR_OK){
  if(fi.fsize!=4||!read_at(p,0,raw,4))return 0;
  unsigned base=get32le(raw);
  if(!base||sd_storage.sec_cnt<=0x800||base>=sd_storage.sec_cnt-0x800)return 0;
  s_printf(p,"%s/file_based",t->path);if(f_stat(p,&fi)!=FR_NO_FILE)return 0;
  t->base=base;
  if(sdmmc_storage_read(&sd_storage,base+0x800,1,sector))return 0;
 }else if(r==FR_NO_FILE){
  s_printf(p,"%s/file_based",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR))return 0;
  s_printf(p,"%s/eMMC/00",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR)||fi.fsize<512)return 0;
  s_printf(p,"%s/eMMC/BOOT0",t->path);
  if(!read_at(p,0x100000,sector,512))return 0;
 }else return 0;
 t->lo=identify(t->range);return t->lo!=0;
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
  if(targets[i].base&&targets[i].base==targets[k].base)targets[i].lo=targets[k].lo=0;
  if(strcmp(targets[i].path,targets[k].path)>0){Target tmp=targets[k];targets[k]=targets[i];targets[i]=tmp;}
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
 if(ini_parse(&list,"bootloader/hekate_ipl.ini",false))return;
 unsigned i=0;
 LIST_FOREACH_ENTRY(ini_sec_t,sec,&list,link){
  if(sec->type!=INI_CHOICE)continue;
  if(!i){if(strcmp(sec->name,"config"))break;i++;continue;}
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
    if(strcmp(v,"atmosphere/package3")&&strcmp(v,"/atmosphere/package3"))bad=1;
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
     if(path&&strcmp(path,t->path))continue;
     if(t->index&&(!path||t->exact))continue;
     t->index=i;t->exact=path!=NULL;strcpy(t->label,sec->name);strcpy(t->id,id?id:"");
    }
   }
  }
  i++;
 }
 ini_free(&list);
}
static int encode9(u8*cfg,Target*t){
 if(!t->lo||!t->index||t->index>255)return 0;
 memset(cfg,0,0x84);
 cfg[0]=BOOT_CFG_AUTOBOOT_EN;
 if(t->id[0]){cfg[0]|=BOOT_CFG_FROM_ID;strcpy((char*)cfg+4,t->id);}
 else cfg[1]=t->index;
 if(!t->exact){cfg[0]|=BOOT_CFG_TO_EMUMMC;strcpy((char*)cfg+12,t->path);}
 return 1;
}
static int recheck9(u8*cfg){
 Target before=targets[choice],now=before;
 if(!target_read(&now)||now.base!=before.base||now.lo!=before.lo)return 0;
 for(unsigned i=0;i<nt;i++){targets[i].index=targets[i].exact=0;targets[i].id[0]=0;}
 entries();
 Target*t=&targets[choice];
 return t->index==before.index&&t->exact==before.exact&&!strcmp(t->id,before.id)&&
  !strcmp(t->label,before.label)&&encode9(cfg,t);
}
static const char*stat9(int s){return s>0?"OK":s<0?"No":"?";}
static int am9(unsigned v){return limit?support9(0,ams&0xffffff00,v,limit):0;}
static int he9(unsigned v){return support9(1,hkver,v,0);}
static void both9(char*s,unsigned v){s_printf(s,"AMS %s    Hekate %s",stat9(am9(v)),stat9(he9(v)));}
static int any9(unsigned c,unsigned v,unsigned cap){
 if(support9(c,v,real9,cap)==1)return 1;
 for(unsigned j=0;j<nt;j++)if(support9(c,v,targets[j].lo,cap)==1)return 1;
 return 0;
}
int install_ok9(unsigned c,unsigned v,unsigned cap){return any9(c,v,cap);}

static void scan_extra(void){
 nextra=pos=0;
 DIR dir;FILINFO fi;
 if(f_opendir(&dir,"bootloader/payloads")!=FR_OK)return;
 while(nextra<32&&f_readdir(&dir,&fi)==FR_OK&&fi.fname[0]){
  unsigned n=strlen(fi.fname);
  if(n<5||n>=80||fi.fattrib&AM_DIR||fi.fsize<256||fi.fsize>0x2ff00)continue;
  if(strcmp(fi.fname+n-4,".bin")&&strcmp(fi.fname+n-4,".BIN"))continue;
  if(!strcmp(fi.fname,"WiFiDownloader.bin"))continue;
  strcpy(extras[nextra++],fi.fname);
 }
 f_closedir(&dir);
}
static lv_res_t update_choice(lv_obj_t*b,const char*t){
 int repair=!strcmp(t,"Reinstall");
 int go=repair||!strcmp(t,"Continue");gui_mbox_close(b);
 if(go&&question==1){nx_install=repair?2:1;gui_show(gui_wifi_scan);}
 else if(go){
  lv_label_set_text(msg,"Restoring backup. Keep power connected.");gui_refresh_now();
  int ok=component9==3?self_recover(1):component9?hk_recover(1):nx_recover(1);
  if(ok==1)gui_show(gui_launcher);
  else {recovery=-1;lv_label_set_text(msg,"Restore unavailable or files changed. Restart NX Boot before launch.");}
 }
 return LV_RES_INV;
}
static lv_res_t prompt7(int op){
 if(recovery<0){lv_label_set_text(msg,"Pending recovery. Check SD and restart.");return LV_RES_OK;}
 if(op==1&&!nx_required){lv_label_set_text(msg,"Cannot verify sysMMC or active emuMMC. Download only.");return LV_RES_OK;}
 question=op;static const char*buttons[]={"\221Continue","\221Cancel",""};
 static const char*install_buttons[]={"\221Continue","\221Reinstall","\221Cancel",""};
 gui_mbox(component9==3?(op==1?"Install signed NX Boot GUI? Keep power connected.\nRestart after updating. VOL+ loads rescue.":"Restore previous NX Boot GUI? Restart afterwards."):component9?(op==1?"Install Hekate and Nyx on SD? Reinstall allows the same version.\nKeep external recovery media and power connected.":"Restore the last Hekate backup?"):op==1?"Continue updates only if newer. Reinstall also allows the same version.\nBacks up and replaces 13 files including reboot_payload.bin and hbmenu.nro.\nKeep power connected.":"Restore the last backup? Newly installed files will be removed.",op==1?install_buttons:buttons,update_choice);
 return LV_RES_OK;
}
static lv_res_t automatic(lv_obj_t*b){return prompt7(1);}
static lv_res_t rollback(lv_obj_t*b){return prompt7(2);}
static lv_res_t wifi(lv_obj_t*b){nx_install=0;gui_show(gui_wifi_scan);return LV_RES_OK;}
static lv_res_t confirm(lv_obj_t*b,const char*txt){
 if(strstr(txt,"Start")){
  char path[128];
  if(pending==4)s_printf(path,"bootloader/payloads/%s",extras[pos]);
  const char*one=path,*used=NULL;u32 size=0;int err=0;
  u8*data=payload_load(pending==4?&one:hk,pending==4?1:ARRAY_SIZE(hk),&used,&size,&err);
  if(!data){
   g_sd_ok=sd_initialize(false)==0;lv_label_set_text(msg,"Payload missing or unsupported size.");
  }else if(pending!=4&&(size<0x120||memcmp(data+0x118,"ICTC",4))){
   free(data);lv_label_set_text(msg,"Unrecognized Hekate header. Launch cancelled.");
  }else{
   if(pending!=4){
    u8*cfg=data+0x94;
    memset(cfg,0,0x84);cfg[0]=1;cfg[1]=slot[pending];
    if(pending&&(hk_header(data+0x118)!=hkver||(pending==2&&!recheck9(cfg)))){
     free(data);lv_label_set_text(msg,"Target changed. Launch cancelled.");gui_mbox_close(b);return LV_RES_INV;
    }
   }
   gui_dbg_end();gui_clock_fast(false);ram_payload_run(data,size);
  }
 }
 gui_mbox_close(b);return LV_RES_INV;
}
static lv_res_t ask(lv_obj_t*b){
 for(pending=0;pending<5;pending++)if(actions[pending]==b)break;
 if(recovery<0){lv_label_set_text(msg,"Recovery pending. Restart NX Boot.");return LV_RES_OK;}
 if(pending>=5)return LV_RES_OK;
 if(block[pending]){lv_label_set_text(msg,block[pending]);return LV_RES_OK;}
 static const char*buttons[]={"\221Start","\221Cancel",""};
 char text[240];s_printf(text,"Start %s?\n%s",names[pending],pending==4?extras[pos]:pending?picked[pending]:"SD Hekate");
 if(pending==2)s_printf(text,"Start %s?\n%s\n%s",targets[choice].path,picked[2],targets[choice].exact?"Pinned emupath":"One-time path");
 gui_mbox(text,buttons,confirm);return LV_RES_OK;
}
#define DIM8 LV_COLOR_HEX(0xBAC4D0)
#define MINT8 LV_COLOR_HEX(0x59EAC5)
#define BLUE8 LV_COLOR_HEX(0x87BBFF)
#define GOLD8 LV_COLOR_HEX(0xFFCA80)
static lv_style_t card8,press8,tool8;
static lv_obj_t *page8(const char *title,int home){
 lv_obj_t*w=gui_named_window(title,home?ICON_WRENCH "  Tools":ICON_LEFT "  Back");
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
static lv_obj_t*tile8(lv_obj_t*w,unsigned i,const char*ic,const char*name,const char*sub,const char*state,lv_color_t color,lv_action_t fn){
 lv_obj_t*b=key8(w,52+400*i,158,376,284,fn);
 txt8(b,&gui_icons_100,color,ic,-1,24);
 txt8(b,&gui_font_30,GUI_COL_TEXT,name,-1,140);
 txt8(b,&gui_font_20,DIM8,sub,-1,189);
 txt8(b,&gui_font_20,color,state,-1,234);
 return b;
}
static lv_obj_t*shortcut8(lv_obj_t*w,int i,const char*ic,const char*t,lv_action_t fn){
 lv_obj_t*b=key8(w,52+400*i,474,376,96,fn);
 txt8(b,&gui_icons_30,MINT8,ic,26,33);
 txt8(b,&gui_font_25,GUI_COL_TEXT,t,82,31);
 txt8(b,&gui_icons_20,DIM8,ICON_RIGHT,330,38);
 return b;
}
static void heading8(lv_obj_t*w,const char*t,const char*detail){
 txt8(w,&gui_font_30,GUI_COL_TEXT,t,52,91);
 lv_obj_t*l=txt8(w,&gui_font_20,DIM8,detail,0,0);
 lv_obj_align(l,NULL,LV_ALIGN_IN_TOP_RIGHT,-52,98);
}
static void footer8(lv_obj_t*w,const char*text){
 msg=txt8(w,&gui_font_20,recovery<0?GOLD8:DIM8,recovery<0?"Recovery pending. Check SD and restart.":text,52,602);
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
 lv_obj_t*w=page8("Payloads",0);char line[100];
 s_printf(line,"%d files     /     Page %d of %d",nextra,first8/5+1,nextra?(nextra+4)/5:1);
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
 else txt8(w,&gui_font_25,DIM8,"No compatible .bin files found.",-1,300);
 footer8(w,"Select a file to review it before launch.");
 if(first8){actions[1]=key8(w,844,574,180,62,move8);txt8(actions[1],&gui_font_20,GUI_COL_TEXT,"Previous",-1,17);}
 if(first8+5<nextra){actions[2]=key8(w,1048,574,180,62,move8);txt8(actions[2],&gui_font_20,GUI_COL_TEXT,"Next",-1,17);}
}
static lv_res_t files_open8(lv_obj_t*b){first8=0;gui_show(files8);return LV_RES_INV;}
static lv_res_t updates_open8(lv_obj_t*b){gui_show(gui_updates);return LV_RES_INV;}
static lv_res_t unavailable8(lv_obj_t*b){
 lv_label_set_text(msg,"No restore record found on this SD card.");return LV_RES_OK;
}
static int recover_all(void){
 int a=nx_recover(0),h=hk_recover(0),x=self_recover(0);
 return a<0||h<0||x<0?-1:a||h||x;
}
static void read_versions(void){
 recovery=-1;nx_required=nx_installed=nx_install=0;hkver=real9=nt=ams=limit=0;
 memset(slot,0,sizeof slot);memset(block,0,sizeof block);
 nextra=pos=0;strcpy(realtext,"Unknown");
 if(!g_sd_ok||sd_mount())return;
 recovery=recover_all();db_load9();load10();hkver=hk_scan();package();
 real9=sysver(realtext);enumerate9();entries();scan_extra();
 if(real9)nx_required=1;
 for(unsigned i=0;i<nt;i++)if(targets[i].lo)nx_required=1;
 if(component9==3)nx_required=1;
 nx_installed=component9==3?SELFVER:component9==1?hkver:ams&0xffffff00;
}
static lv_obj_t *emurows[5];
static unsigned page9;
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
  if(!t->index||am9(t->lo)!=1||he9(t->lo)!=1){
   lv_label_set_text(msg,!t->index?"Need a matching emummcforce=1 entry.":"Compatibility unknown or unsupported.");return LV_RES_OK;
  }
  actions[2]=b;slot[2]=t->index;strcpy(picked[2],t->label);return ask(b);
 }
 return LV_RES_OK;
}
static void show_targets(void){
 lv_obj_t*w=page8("Select emuMMC",0);char line[140];
 s_printf(line,"Page %d / %d     DB %d",page9/5+1,nt?(nt+4)/5:1,revision9());
 heading8(w,"Virtual systems",line);
 for(unsigned i=0;i<5&&page9+i<nt;i++){
  Target*t=&targets[page9+i];lv_obj_t*b=emurows[i]=key8(w,52,150+i*81,1176,70,pick9);
  char name[24]={0};memcpy(name,t->path+7,16);
  txt8(b,&gui_font_20,GUI_COL_TEXT,name,20,22);
  txt8(b,&gui_font_20,DIM8,t->base?"RAW":"FILE",300,22);
  txt8(b,&gui_font_20,DIM8,t->lo?t->range:"Unknown",395,22);
  both9(line,t->lo);
  txt8(b,&gui_font_20,am9(t->lo)==1&&he9(t->lo)==1?MINT8:GOLD8,line,653,22);
  s_printf(line,t->index?"Entry %d":"No entry",t->index);
  txt8(b,&gui_font_20,t->index?GUI_COL_TEXT:GOLD8,line,1010,22);
 }
 if(nt)lv_group_focus_obj(emurows[0]);
 else txt8(w,&gui_font_25,DIM8,"No raw_based or file_based markers found.",-1,297);
 footer8(w,"Estimated HOS ranges. Unknown targets are locked.");
 if(page9){actions[1]=key8(w,844,574,180,62,switchpage9);txt8(actions[1],&gui_font_20,GUI_COL_TEXT,"Previous",-1,17);}
 if(page9+5<nt){actions[3]=key8(w,1048,574,180,62,switchpage9);txt8(actions[3],&gui_font_20,GUI_COL_TEXT,"Next",-1,17);}
}
static lv_res_t select9(lv_obj_t*b){page9=0;gui_show(show_targets);return LV_RES_INV;}
static lv_res_t dbget9(lv_obj_t*b){
 component9=2;nx_install=0;gui_show(gui_wifi_scan);return LV_RES_INV;
}
static lv_res_t choose_app9(lv_obj_t*b){
 component9=b==actions[3]?3:b==actions[1];gui_show(component_page9);return LV_RES_INV;
}
static void ver9(char*out,unsigned v){
 if(v)s_printf(out,"Installed %d.%d.%d",v>>24,(v>>16)&255,(v>>8)&255);
 else strcpy(out,"Not detected");
}
void gui_updates(void){
 lv_obj_t*w=page8("Updates",0);char line[150],v[70];
 read_versions();
 if(latest10(4))s_printf(line,"Signed catalog  v%d",latest10(4));else strcpy(line,"Connect to check versions");
 heading8(w,"Choose a component",line);
 const char *names10[]={"Atmosphere","Hekate","Compatibility","NX Boot"};
 unsigned installed[]={ams&0xffffff00,hkver,revision9(),SELFVER};
 for(int i=0;i<4;i++){
  int x=52+600*(i%2),y=158+212*(i/2);
  unsigned value=latest10(i);
  lv_obj_t*b=actions[i]=key8(w,x,y,576,188,i==2?dbget9:choose_app9);
  txt8(b,&gui_icons_30,i==2?GOLD8:MINT8,i==0?ICON_WIFI:i==1?ICON_COGS:i==2?ICON_SHIELD:ICON_CHIP,32,32);
  txt8(b,&gui_font_30,GUI_COL_TEXT,names10[i],88,28);
  if(i==2)s_printf(v,"Installed database  %d",installed[i]);else ver9(v,installed[i]);
  txt8(b,&gui_font_20,DIM8,v,88,82);
  if(!value)strcpy(line,i==2?"Check signed rules":"Manage files");
  else if(i==2)s_printf(line,"Cached revision  %d    /    Check",value);
  else s_printf(line,"%s  %d.%d.%d    /    Manage",value>installed[i]?"Available":"Cached",value>>24,value>>16&255,value>>8&255);
  txt8(b,&gui_font_20,value>installed[i]?GOLD8:MINT8,line,88,125);
 }
 footer8(w,"Connect to refresh all versions. Only the selected component is updated.");
 lv_group_focus_obj(actions[0]);
}
void component_page9(void){
 lv_obj_t*w=page8(component9==3?"NX Boot":component9?"Hekate":"Atmosphere",0);char line[140];
 gui_set_back(gui_updates);read_versions();ver9(line,nx_installed);
 heading8(w,component9==3?"Test channel":"Stable release",line);
 lv_obj_t*first=tile8(w,0,ICON_WIFI,"Download ZIP","Save to SD:/nxwifi","Download only",BLUE8,wifi);
 tile8(w,1,ICON_REFRESH,"Auto install","Back up and update files",component9==3?"Verify signature":nx_required?"Check compatibility":"Check system first",nx_required?MINT8:GOLD8,automatic);
 FILINFO log;
 int backup=recovery>=0&&f_stat(component9==3?"nxwifi/restoreX.dat":component9?"nxwifi/restoreH.dat":"nxwifi/restore7.dat",&log)==FR_OK;
 tile8(w,2,ICON_SHIELD,"Rollback","Restore the last backup",backup?"Backup found":"No backup yet",backup?GOLD8:DIM8,backup?rollback:unavailable8);
 lv_group_focus_obj(first);
 txt8(w,&gui_icons_30,MINT8,ICON_INFO,52,487);
 txt8(w,&gui_font_25,GUI_COL_TEXT,"Before installing",105,486);
 txt8(w,&gui_font_20,DIM8,component9==3?"Updates gui.bin only. Restart after install. Hold VOL+ at launch to load rescue.":component9?"Updates bootloader/sys and update.bin. Preserves INI files, payloads and custom icons.":"Updates 13 files including reboot_payload.bin and hbmenu.nro. Keep power connected.",105,530);
 footer8(w,"Unknown releases require updated compatibility rules. Each system is checked separately.");
}
void gui_launcher(void){
 lv_obj_t*w=page8("NX Boot    /    0.10.0",1);
 component9=0;read_versions();char line[150],state[80],ver[60];
 ver9(ver,hkver);if(hkver)s_printf(ver,"%d.%d.%d",hkver>>24,(hkver>>16)&255,(hkver>>8)&255);
 if(ams)s_printf(line,"AMS %d.%d.%d    /    Hekate %s    /    DB %d",ams>>24,(ams>>16)&255,(ams>>8)&255,ver,revision9());
 else s_printf(line,"AMS unknown    /    Hekate %s    /    DB %d",ver,revision9());
 heading8(w,"Launch system",line);
 for(unsigned i=1;i<=3;i++){
  if(i==2){
   s_printf(line,"%d detected",nt);
   unsigned count=0;for(unsigned j=0;j<nt;j++)if(targets[j].index&&am9(targets[j].lo)==1&&he9(targets[j].lo)==1)count++;
   s_printf(state,"%d ready   /   Select",count);
   actions[2]=tile8(w,1,ICON_SDCARD,"emuMMC CFW",line,state,MINT8,select9);continue;
  }
  if(!slot[i])block[i]="No matching Hekate entry";
  else if(am9(real9)!=1||he9(real9)!=1)block[i]="Unknown or unsupported version. Check Updates.";
  s_printf(line,"HOS  %s",realtext);both9(state,real9);
  actions[i]=tile8(w,i-1,i==1?ICON_CHIP:ICON_SHIELD,names[i],line,state,block[i]?GUI_COL_WARN:i==1?BLUE8:GOLD8,ask);
 }
 actions[0]=shortcut8(w,0,ICON_COGS,"Hekate",ask);
 shortcut8(w,1,ICON_WIFI,"Updates",updates_open8);
 shortcut8(w,2,ICON_LIST,"Payloads",files_open8);
 footer8(w,recovery>0?"Backup restored. Check launch entries.":"HOS ranges are estimates. ? means unknown. Stock runs via Hekate.");
 lv_group_focus_obj(nt?actions[2]:!block[1]?actions[1]:actions[0]);
}
