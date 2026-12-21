/* Only fixed destinations may reach FatFs. No ZIP or journal path is executed. */
#ifndef SIM
#include "gui.h"
#include <sec/se.h>
#include <storage/sd.h>
extern void status7(const char*t);
#define SHOW(t) status7(t)
#else
#include "sim.h"
#endif
#include "miniz_tinfl.h"
#include "batch23_ops.h"
#ifndef SIM
extern int install_ok9(unsigned,unsigned,unsigned);
#else
#define install_ok9(c,v,cap) 1
#endif
#define MAXFILE (16u*1024*1024)
static int old14;
#define PATH14(name) (old14?"nxwifi/" name:"nxboot/" name)
#if defined(SELF10) && !defined(SIM)
extern int legacy_gui14(void);
#define RUN_OLD14 legacy_gui14()
#elif defined(SELF10) && defined(TEST_LEGACY14)
#define RUN_OLD14 1
#else
#define RUN_OLD14 0
#endif
#ifdef SELF10
#define ACTIVE PATH14("pendingX.dat")
#define DONE PATH14("restoreX.dat")
#define TEMP PATH14("prepareX.dat")
#define nx_apply self_apply
#define nx_success12 self_success12
#define nx_recover self_recover
#define nx_batch23 self_batch23
#define BAK9 "x%d"
#define MAGIC9 0x584e3130u
static const char *dest7[]={NULL};
static const char *dirs7[]={NULL};
#define N7 1
#elif defined(HK9)
#define ACTIVE PATH14("pendingH.dat")
#define DONE PATH14("restoreH.dat")
#define TEMP PATH14("prepareH.dat")
#define nx_apply hk_apply
#define nx_success12 hk_success12
#define nx_recover hk_recover
#define nx_batch23 hk_batch23
#define BAK9 "h%d"
#define MAGIC9 0x39484B4Eu
static const char *const dest7[]={"bootloader/sys/emummc.kipm","bootloader/sys/l4t/bpmpfw.bin","bootloader/sys/l4t/bpmpfw_b01.bin","bootloader/sys/l4t/mtc_tbl_b01.bin","bootloader/sys/l4t/sc7entry.bin","bootloader/sys/l4t/sc7exit.bin","bootloader/sys/l4t/sc7exit_b01.bin","bootloader/sys/libsys_lp0.bso","bootloader/sys/libsys_minerva.bso","bootloader/sys/nyx.bin","bootloader/sys/res.pak","bootloader/sys/thk.bin","bootloader/update.bin"};
static const char *const dirs7[]={"bootloader","bootloader/sys","bootloader/sys/l4t","bootloader/ini","bootloader/res","bootloader/payloads"};
#define N7 13
#else
#define BAK9 "b%d"
#define MAGIC9 0x3742584eu
#define ACTIVE PATH14("pending7.dat")
#define DONE PATH14("restore7.dat")
#define TEMP PATH14("prepare7.dat")
static const char *const dest7[]={
 "atmosphere/config_templates/exosphere.ini","atmosphere/config_templates/override_config.ini",
 "atmosphere/config_templates/stratosphere.ini","atmosphere/config_templates/system_settings.ini",
 "atmosphere/hbl.nsp","atmosphere/hbl_html/accessible-urls/accessible-urls.txt",
 "atmosphere/reboot_payload.bin","atmosphere/stratosphere.romfs","hbmenu.nro",
 "switch/daybreak.nro","switch/haze.nro","switch/reboot_to_payload.nro","atmosphere/package3"
};
static const char *const dirs7[]={"atmosphere","atmosphere/config","atmosphere/config_templates","atmosphere/fatal_errors","atmosphere/flags","atmosphere/hbl_html","atmosphere/hbl_html/accessible-urls","atmosphere/kip_patches","switch"};
#define N7 13
#endif
typedef struct {u32 magic,id,exists,version,oldsz[N7],oldcrc[N7],sz[N7],crc[N7],check;} Journal;
static Journal j7;
static int committed12;
int nx_success12(void){return committed12;}
/* All installers run synchronously on the same GUI thread. The BDK
 * no-defrag allocator advances even after free(), so never allocate a
 * fresh 16 MiB block per stage, commit, integrity check or undo. */
#if defined(SELF10) || defined(HK9)
extern u8 *installer_buffer23(void);
#else
u8 *installer_buffer23(void){
 static u8 *area;
 if(!area)area=malloc(MAXFILE);
 return area;
}
#endif
static u8 *scratch;
static u32 table7[256];
static void crc_init(void){
 for(u32 i=0;i<256;i++){u32 v=i;for(int k=0;k<8;k++)v=v&1?(v>>1)^0xedb88320:v>>1;table7[i]=v;}
}
static u32 crc7(const void*ptr,u32 n){
 const u8*b=ptr;u32 c=~0u;while(n--)c=(c>>8)^table7[(c^*b++)&255];return ~c;
}
static u32 rd(const u8*p){return p[0]|p[1]<<8|p[2]<<16|((u32)p[3]<<24);}
static u32 word7(const u8*p){return p[0]|p[1]<<8;}
static int state7(const char*p,u32*n){
 FILINFO f;FRESULT r=f_stat(p,&f);
 if(r==FR_NO_FILE||r==FR_NO_PATH)return 0;
 if(r!=FR_OK||(f.fattrib&AM_DIR)||f.fsize>MAXFILE)return -1;
 if(n)*n=f.fsize;
 return 1;
}
static int read7(const char*p,void*b,u32 n){
 FIL f;UINT got=0;if(f_open(&f,p,FA_READ)!=FR_OK)return 0;
 int ok=f_size(&f)==n&&f_read(&f,b,n,&got)==FR_OK&&got==n;
 return f_close(&f)==FR_OK&&ok;
}
static int put7(const char*p,const void*b,u32 n,u32 crc){
 FIL f;UINT out=0;if(f_open(&f,p,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return 0;
 int ok=f_write(&f,b,n,&out)==FR_OK&&out==n;
 return f_close(&f)==FR_OK&&ok&&read7(p,scratch,n)&&crc7(scratch,n)==crc;
}
static void select14(int old){
 old14=old;
#ifdef SELF10
 dest7[0]=PATH14("gui.bin");
 dirs7[0]=old?"nxwifi":"nxboot";
#endif
}
static void slot7(char*p,int i,char type){
 s_printf(p,PATH14(BAK9 "/%c%d.bin"),j7.id,type,i);
}
static int valid7(const char*p){
 return read7(p,&j7,sizeof j7)&&j7.magic==MAGIC9&&j7.id<10000&&
 j7.check==crc7(&j7,sizeof j7-4);
}
static int matches7(const char*p,u32 n,u32 c){
 return n<=MAXFILE&&read7(p,scratch,n)&&crc7(scratch,n)==c;
}
static int check_restore7(int manual,int untouched){
 char p[64];
 // Preflight every backup and live target before touching any of them.
 for(int i=0;i<N7;i++){
  slot7(p,i,'o');
  if((j7.exists&(1u<<i))&&!matches7(p,j7.oldsz[i],j7.oldcrc[i]))return 0;
  int st=state7(dest7[i],NULL);
  if(st<0||(manual&&!st))return 0;
  if(untouched){
   if(st!=!!(j7.exists&(1u<<i))||
      (st&&!matches7(dest7[i],j7.oldsz[i],j7.oldcrc[i])))return 0;
   continue;
  }
  if(st&&!matches7(dest7[i],j7.sz[i],j7.crc[i])&&
      (!(j7.exists&(1u<<i))||!matches7(dest7[i],j7.oldsz[i],j7.oldcrc[i])))return 0;
 }
 return 1;
}
static int restore7(int manual){
 const char*marker=manual?DONE:ACTIVE;char p[64];
 if(!valid7(marker)||!check_restore7(manual,0))return 0;
 if(manual&&f_rename(DONE,ACTIVE)!=FR_OK)return 0;
 for(int i=N7-1;i>=0;i--){
  const char*t=dest7[i];int st=state7(t,NULL);if(st<0)return 0;
  if(j7.exists&(1u<<i)){
   if(st&&matches7(t,j7.oldsz[i],j7.oldcrc[i]))continue;
   slot7(p,i,'o');
   if(!matches7(p,j7.oldsz[i],j7.oldcrc[i]))return 0;
   char tmp[64];slot7(tmp,i,'r');
   if(!matches7(tmp,j7.oldsz[i],j7.oldcrc[i])){
    if(state7(tmp,NULL)==1&&f_unlink(tmp)!=FR_OK)return 0;
    if(!matches7(p,j7.oldsz[i],j7.oldcrc[i])||!put7(tmp,scratch,j7.oldsz[i],j7.oldcrc[i]))return 0;
   }
   if(st&&f_unlink(t)!=FR_OK)return 0;
   if(f_rename(tmp,t)!=FR_OK||!matches7(t,j7.oldsz[i],j7.oldcrc[i]))return 0;
  }else if(st&&f_unlink(t)!=FR_OK)return 0;
 }
 return f_unlink(ACTIVE)==FR_OK;
}
// A cut between writing TEMP and promoting it to ACTIVE leaves the
// live files untouched. Only remove our own intact, uncommitted marker.
// valid7 loads j7, so call this before building any new in-memory journal.
static int discard_prepare12(void){
 int state=state7(TEMP,NULL);
 if(!state)return 1;
 if(state<0||!valid7(TEMP)||!j7.version||(j7.exists>>N7))return 0;
#ifdef SELF10
 if(!j7.exists)return 0;
#endif
 char p[64];u32 size,total=0;
 for(int i=0;i<N7;i++){
  slot7(p,i,'n');
  if(!j7.sz[i]||state7(p,&size)!=1||size!=j7.sz[i]||
     (total+=size)>40*1024*1024)return 0;
  if(j7.exists&(1u<<i)){
   slot7(p,i,'o');
   if(state7(p,&size)!=1||size!=j7.oldsz[i])return 0;
  }else if(j7.oldsz[i]||j7.oldcrc[i])return 0;
 }
 if(state7("nxboot/pending7.dat",NULL)!=0||
    state7("nxboot/pendingH.dat",NULL)!=0||
    state7("nxboot/pendingX.dat",NULL)!=0||
    state7("nxwifi/pending7.dat",NULL)!=0||
    state7("nxwifi/pendingH.dat",NULL)!=0||
    state7("nxwifi/pendingX.dat",NULL)!=0)return 0;
 return f_unlink(TEMP)==FR_OK;
}
static int recover_at14(int manual){
 int st=state7(ACTIVE,NULL);
 if(st<0||(st&&manual))return -1;
 if(!st&&!manual){discard_prepare12();return 0;}
 scratch=installer_buffer23();if(!scratch)return -1;
 int ok=restore7(manual);scratch=NULL;return ok?1:-1;
}
#ifndef SELF10
/* Only the active, referenced rollback slot migrates. Old and new GUI
 * slots must never be merged; they describe different live files.
 * If power is lost after moving a folder, revalidate each referenced
 * backup under the destination before moving its marker on the next boot. */
static int backups14(void){
 char p[64];
 if(!j7.version||(j7.exists>>N7))return 0;
 scratch=installer_buffer23();if(!scratch)return 0;
 int ok=1;
 for(int i=0;i<N7&&ok;i++)if(j7.exists&(1u<<i)){
  slot7(p,i,'o');
  ok=matches7(p,j7.oldsz[i],j7.oldcrc[i]);
 }
 scratch=NULL;return ok;
}
static void migrate_done14(void){
 select14(0);if(state7(DONE,NULL)!=0)return;
 const char *dest=DONE;
 select14(1);if(state7(DONE,NULL)!=1||!valid7(DONE))return;
 const char *src=DONE;
 char prev[48],now[48];FILINFO fi;
 s_printf(prev,"nxwifi/" BAK9,j7.id);s_printf(now,"nxboot/" BAK9,j7.id);
 FRESULT r=f_stat(prev,&fi);
 if(r==FR_OK){
  if(!(fi.fattrib&AM_DIR)||f_stat(now,&fi)!=FR_NO_FILE||!backups14())return;
  if(f_rename(prev,now)!=FR_OK)return;
 }else if(r!=FR_NO_FILE)return;
 select14(0);
 if(f_stat(now,&fi)==FR_OK&&(fi.fattrib&AM_DIR)&&backups14())
  f_rename(src,dest);
}
#endif
int nx_recover(int manual){
 crc_init();
 select14(1);int old_pending=state7(ACTIVE,NULL);
 select14(0);int pending=state7(ACTIVE,NULL);
 if(pending<0||old_pending<0)return -1;
 if(manual){
  if(old_pending||pending)return -1;
#ifdef SELF10
  select14(RUN_OLD14);
#else
  if(!state7(DONE,NULL))select14(1);
#endif
  return recover_at14(1);
 }
#ifndef SELF10
 if(old_pending&&pending)return -1;
#endif
 select14(1);int a=recover_at14(0);
 if(a<0)return -1;
 select14(0);int b=recover_at14(0);
 if(b<0)return -1;
#ifndef SELF10
 migrate_done14();
#endif
 select14(RUN_OLD14);
 return a||b;
}
static const char*prepare7(const u8*z,u32 len,u32 version,u32 required){
 if(!required)return "Unknown HOS. Download only.";
 if(len<22||len>8*1024*1024||state7(ACTIVE,NULL)!=0)return "Invalid ZIP or pending recovery";
 const u8*end=z+len-22;
 if(rd(end)!=0x06054b50||rd(end+4)||word7(end+20)||word7(end+8)!=word7(end+10)||
    word7(end+10)>64||rd(end+16)>len-22||rd(end+12)!=len-22-rd(end+16))return "Unsupported ZIP layout";
 if(!discard_prepare12())return "Stale journal. Check SD.";
 if(state7(DONE,NULL)!=0&&!valid7(DONE))return "Conflicting restore journal";
 memset(&j7,0,sizeof j7);j7.magic=MAGIC9;j7.version=version;
 char p[64];
 for(;j7.id<10000;j7.id++){
  s_printf(p,PATH14(BAK9),j7.id);FRESULT r=f_mkdir(p);
  if(r==FR_OK)break;
  if(r!=FR_EXIST)return "Cannot create backup folder";
 }
 if(j7.id==10000)return "Archive old backup folders";
 SHOW("正在解压并校验，请勿关机。");
 u32 mask=0,total=0;const u8*c=z+rd(end+16);
 for(u32 k=0;k<word7(end+10);k++){
  if(end-c<46||rd(c)!=0x02014b50||word7(c+8)&~0x800u)return "Invalid ZIP entry";
  u32 n=word7(c+28),span=46+n+word7(c+30)+word7(c+32),off=rd(c+42),comp=rd(c+20),size=rd(c+24),method=word7(c+10),crc=rd(c+16);
  if(!n||n>=96||span>(u32)(end-c)||off>len-30||size>MAXFILE)return "Bad ZIP bounds";
  const u8*l=z+off,*name=c+46;c+=span;
  if(rd(l)!=0x04034b50||word7(l+8)!=method||word7(l+26)!=n||rd(l+18)!=comp||rd(l+22)!=size||rd(l+14)!=crc)return "ZIP headers disagree";
  u32 pos=off+30+n+word7(l+28);
  if(pos>rd(end+16)||comp>rd(end+16)-pos||memcmp(l+30,name,n))return "Invalid ZIP data";
  if(name[n-1]=='/'){if(size||comp)return "Invalid ZIP folder";continue;}
#ifdef HK9
  // The top-level duplicate and optional theme icons are never installed.
  if((n==31&&!memcmp(name,"bootloader/res/icon_payload.bmp",31))||
     (n==30&&!memcmp(name,"bootloader/res/icon_switch.bmp",30)))continue;
  char duplicate[56];s_printf(duplicate,"hekate_ctcaer_%d.%d.%d.bin",version>>24,(version>>16)&255,(version>>8)&255);
  if(n==strlen(duplicate)&&!memcmp(name,duplicate,n))continue;
#endif
#ifdef SELF10
  /* Old clients require the historical ZIP member. Never use a member
   * name to select a destination on disk. */
  int i=!((n==sizeof("nxwifi/gui.bin")-1&&!memcmp(name,"nxwifi/gui.bin",n))||
          (n==sizeof("nxboot/gui.bin")-1&&!memcmp(name,"nxboot/gui.bin",n)));
#else
  int i=0;while(i<N7&&(strlen(dest7[i])!=n||memcmp(name,dest7[i],n)))i++;
#endif
  if(i==N7||(mask&(1u<<i))||!size||(total+=size)>40*1024*1024)return "Unsupported ZIP file list";
  mask|=1u<<i;j7.sz[i]=size;j7.crc[i]=crc;
  if(method==0&&comp==size)memcpy(scratch,z+pos,size);
  else if(method!=8||tinfl_decompress_mem_to_mem(scratch,size,z+pos,comp,0)!=size)return "ZIP inflate failed";
  if(crc7(scratch,size)!=crc)return "ZIP CRC mismatch";
  if(i==N7-1){
#ifdef SELF10
   if(size<65536||size>0x700000||rd(scratch+4)!=0x55475748||
      rd(scratch+8)!=0x81000000+size||rd(scratch+12)!=0x81000000||
      (version>=0x00170000u&&(memcmp(scratch+16,"NX14NX23",8)||rd(scratch+24)!=version)))
     return "Invalid NX Boot GUI";
#elif defined(HK9)
   if(size<0x120||size>0x2ff00||memcmp(scratch+0x118,"ICTC",4))return "Bad Hekate header";
   for(int k=0;k<3;k++)if(scratch[0x11c+k]!=(u8)('0'+((version>>(24-8*k))&255)))return "Hekate version mismatch";
   if(!install_ok9(1,version,0))return "Hekate 兼容性待确认，请先检查更新。";
#else
   if(size<64||rd(scratch+4)>size-32)return "Bad package3";
   const u8*f=scratch+rd(scratch+4);
   if(memcmp(f,"FSS0",4)||rd(f+4)!=size||(rd(f+24)&0xffffff00)!=version)return "package3 version mismatch";
   if(!install_ok9(0,version,rd(f+20)))return "大气层兼容性待确认，请先检查更新。";
   if(rd(f+20)<required)return "HOS exceeds package3 support";
  #endif
  }
  slot7(p,i,'n');if(!put7(p,scratch,size,crc))return "Staging failed. Check SD space";
 }
 if(c!=end||mask!=(1u<<N7)-1)return "Incomplete release ZIP";
 SHOW("正在备份，请勿拔卡。");
 for(unsigned i=0;i<sizeof dirs7/sizeof dirs7[0];i++){
  FRESULT r=f_mkdir(dirs7[i]);if(r!=FR_OK&&r!=FR_EXIST)return "SD directory error";
 }
 for(int i=0;i<N7;i++){
  int st=state7(dest7[i],&j7.oldsz[i]);if(st<0)return "Cannot inspect installed file";
  if(!st)continue;
  if(!read7(dest7[i],scratch,j7.oldsz[i]))return "Backup read failed";
#ifdef SELF10
  if(j7.oldsz[i]<16||j7.oldsz[i]>0x700000||rd(scratch+4)!=0x55475748||
     rd(scratch+8)!=0x81000000+j7.oldsz[i]||rd(scratch+12)!=0x81000000)return "Invalid current GUI";
#endif
  j7.exists|=1u<<i;j7.oldcrc[i]=crc7(scratch,j7.oldsz[i]);slot7(p,i,'o');
  if(!put7(p,scratch,j7.oldsz[i],j7.oldcrc[i]))return "Backup failed. Check SD space";
 }
#ifdef SELF10
 if(!j7.exists)return "Original GUI missing";
 /* Do not sacrifice an existing rescue image to a short write. A file
  * that is not a recognizable GUI is a conflict, never a replacement. */
 const char *rescue=PATH14("rescue.bin");
 char saved[64];slot7(saved,0,'s');
 if(!put7(saved,scratch,j7.oldsz[0],j7.oldcrc[0]))return "Rescue copy failed";
 u32 rn=0;int rs=state7(rescue,&rn);
 if(rs<0||(rs&&(rn<16||rn>0x700000||!read7(rescue,scratch,rn)||
      rd(scratch+4)!=0x55475748||rd(scratch+8)!=0x81000000+rn||
      rd(scratch+12)!=0x81000000||f_unlink(rescue)!=FR_OK)))return "Rescue slot busy";
 if(f_rename(saved,rescue)!=FR_OK||!matches7(rescue,j7.oldsz[0],j7.oldcrc[0]))return "Rescue copy failed";
#endif
 j7.check=crc7(&j7,sizeof j7-4);
 if(state7(TEMP,NULL)!=0)return "Stale journal. Check SD.";
 /* A partial journal in a per-attempt directory cannot poison TEMP. */
 slot7(p,0,'j');
 if(!put7(p,&j7,sizeof j7,crc7(&j7,sizeof j7))||f_rename(p,TEMP)!=FR_OK)return "Journal write failed";
 return NULL;
}
static const char *commit7(void){
 char p[64];
 if(f_rename(TEMP,ACTIVE)!=FR_OK||!valid7(ACTIVE))return "Journal error. Restart NX Boot";
 SHOW("正在安装，请勿关机。");
 for(int i=0;i<N7;i++){
  slot7(p,i,'n');
  if((j7.exists&(1u<<i))&&f_unlink(dest7[i])!=FR_OK)goto undo;
  if(f_rename(p,dest7[i])!=FR_OK||!matches7(dest7[i],j7.sz[i],j7.crc[i]))goto undo;
 }
 if(state7(DONE,NULL)==1&&f_unlink(DONE)!=FR_OK)goto undo;
 if(f_rename(ACTIVE,DONE)!=FR_OK)goto undo;
 committed12=1;
#ifdef SELF10
 return "更新完成，请重启。";
#else
 return "安装完成，请重启。";
#endif
undo:
 SHOW("安装失败，正在恢复备份。");
 return restore7(0)?"Failed. Backup restored.":"Recovery pending. Restart NX Boot";
}
const char *nx_apply(const u8*z,u32 n,u32 v,u32 required){
 committed12=0;crc_init();
 select14(!RUN_OLD14);
 if(state7(ACTIVE,NULL)!=0)return "Pending recovery. Restart NX Boot";
 select14(RUN_OLD14);
 scratch=installer_buffer23();if(!scratch)return "No extraction memory";
 const char*s=prepare7(z,n,v,required);
 if(!s)s=commit7();
 scratch=NULL;return s;
}

/* Estimate space in bytes before touching any destination. Include all ZIP
 * members, backups, an extra GUI rescue copy and the largest restoration
 * scratch file. Cluster rounding is accounted for by the batch planner. */
static int plan23(const u8*z,u32 len){
 if(len<22||len>8388608)return 0;
 const u8 *end=z+len-22;
 if(rd(end)!=0x06054b50||rd(end+16)>len-22||word7(end+10)>64)return 0;
 const u8 *c=z+rd(end+16);
 u32 needed=0,largest=0;
 for(unsigned i=0;i<word7(end+10);i++){
  if(end-c<46||rd(c)!=0x02014b50||rd(c+24)>MAXFILE)return 0;
  u32 span=46+word7(c+28)+word7(c+30)+word7(c+32);
  if(span>(u32)(end-c)||(needed+=rd(c+24))>64u*1024*1024)return 0;
  c+=span;
 }
 if(c!=end||!needed)return 0;
 for(int i=0;i<N7;i++){
  u32 n=0;
  if(state7(dest7[i],&n)<0)return 0;
  needed+=n;
  if(n>largest)largest=n;
 }
#ifdef SELF10
 needed+=largest;
#endif
 return needed+largest+len;
}
static int ref23(const char *path,const Part23 *part){
 return valid7(path)&&!memcmp(&j7,part->journal,sizeof j7);
}
static int operate23(int op,Part23 *part,const u8 *zip,u32 n,u32 version){
 _Static_assert(sizeof j7<=sizeof part->journal,"batch slot too small");
 if(op==STAGE23){
  committed12=0;
  if(prepare7(zip,n,version,1))return 0;
  memcpy(part->journal,&j7,sizeof j7);return 1;
 }
 if(op==INSTALL23){
  if(!ref23(TEMP,part)||!check_restore7(0,1))return 0;
  commit7();return committed12;
 }
 /* Recovery can itself be interrupted. Distinguish an exact old journal
  * from a still staged update, a committed update and an already undone
  * one. Never roll back an unrelated earlier or later restore slot. */
 int active=state7(ACTIVE,NULL),temp=state7(TEMP,NULL),done=state7(DONE,NULL);
 if(active<0||temp<0||done<0||(active&&temp))return 0;
 int ours=done&&ref23(DONE,part);
 if(op==CHECK_MANUAL23)return ours&&!active&&!temp&&check_restore7(1,0);
 if(active||temp){
  if(ours||!ref23(active?ACTIVE:TEMP,part))return 0;
  if(op==UNDO23)return active?restore7(0):f_unlink(TEMP)==FR_OK;
  return check_restore7(0,temp);
 }
 if(ours)return op==UNDO23?restore7(1):check_restore7(1,0);
 memcpy(&j7,part->journal,sizeof j7);
 return j7.magic==MAGIC9&&j7.id<10000&&j7.check==crc7(&j7,sizeof j7-4)&&
        check_restore7(0,1);
}
int nx_batch23(int op,Part23 *part,const u8 *zip,u32 n,u32 version){
 crc_init();
 select14(1);if(state7(ACTIVE,NULL)!=0)return 0;
 select14(0);
 if(op==PLAN23)return plan23(zip,n);
 if(op==HAS23)return state7(ACTIVE,NULL)==0&&ref23(DONE,part);
 scratch=installer_buffer23();if(!scratch)return 0;
 int ok=operate23(op,part,zip,n,version);
 scratch=NULL;return ok;
}
