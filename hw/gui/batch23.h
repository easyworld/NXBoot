/* Included from gui_wifi.c. One durable intent across the independent
 * component journals. Only active files require recovery: a power cut
 * while staging has not yet touched a bootable file. */
#include "batch23_ops.h"
#ifndef SIM
#include <power/max17050.h>
#include <power/bq24193.h>
#endif
extern int db_signed23(const u8 *,unsigned),db_preview23(const u8 *,unsigned);
extern void db_end23(void);
extern int legacy_gui14(void);

#define TX_ACTIVE23 "nxboot/pending23.dat"
#define TX_DONE23   "nxboot/restore23.dat"
#define TX_MAGIC23  0x3142584eu
typedef struct {
    u32 magic,mask,old_gui,db_slot,old_size,new_size;
    Part23 apps[3];
    u8 previous[4096],next[4096];
    u32 check;
} Batch23;
static Batch23 tx23;
static union {Batch23 header;u8 bytes[sizeof(Batch23)];} readback23 __attribute__((aligned(8)));
#define verify23 readback23.bytes
static BatchOp23 *const op23[]={nx_batch23,hk_batch23,self_batch23};

static u32 checksum23(const Batch23 *tx){
    const u8 *p=(const u8 *)tx;
    u32 c=~0u;
    for(unsigned n=0;n<sizeof *tx-4;n++){
        c^=p[n];
        for(unsigned k=0;k<8;k++)c=c&1?(c>>1)^0xedb88320u:c>>1;
    }
    return ~c;
}
/* -1 is a conflict or I/O failure. Never treat it as a missing path. */
static int read23(const char *p,void *data,u32 cap){
    FILINFO info;FRESULT r=f_stat(p,&info);
    if(r==FR_NO_FILE||r==FR_NO_PATH)return 0;
    if(r!=FR_OK||(info.fattrib&AM_DIR)||!info.fsize||info.fsize>cap)return -1;
    FIL f;UINT got=0;
    if(f_open(&f,p,FA_READ)!=FR_OK)return -1;
    int ok=f_size(&f)==info.fsize&&f_read(&f,data,info.fsize,&got)==FR_OK&&got==info.fsize;
    return f_close(&f)==FR_OK&&ok?(int)got:-1;
}
static int valid_tx23(const Batch23 *t){
    if(t->magic!=TX_MAGIC23||t->check!=checksum23(t)||!t->mask||t->mask>15)return 0;
    if(!(t->mask&8))return !t->old_size&&!t->new_size&&!t->db_slot;
    return (t->db_slot==1||t->db_slot==2)&&t->old_size<=sizeof t->previous&&
           t->new_size<=sizeof t->next&&db_signed23(t->next,t->new_size)&&
           (!t->old_size||db_signed23(t->previous,t->old_size));
}
static int load_tx23(const char *path){
    int n=read23(path,&tx23,sizeof tx23);
    if(!n)return 0;
    return n==sizeof tx23&&valid_tx23(&tx23)?1:-1;
}
/* Write and read back a complete file before promoting it. Never truncate
 * or unlink an unknown temporary file, even after an interrupted write. */
static int put_temp23(char *tmp,const void *data,u32 n){
    FIL f;UINT count=0;
    for(unsigned k=0;k<64;k++){
        s_printf(tmp,"nxboot/stage23.%d.tmp",k);
        FRESULT r=f_open(&f,tmp,FA_WRITE|FA_CREATE_NEW);
        if(r==FR_EXIST)continue;
        if(r!=FR_OK)return 0;
        int ok=f_write(&f,data,n,&count)==FR_OK&&count==n;
        return f_close(&f)==FR_OK&&ok&&read23(tmp,verify23,n)==(int)n&&!memcmp(data,verify23,n);
    }
    return 0;
}
static const char *db_path23(void){
    return tx23.db_slot==1?"nxboot/cacheA.db":"nxboot/cacheB.db";
}
enum { MISSING23,PREVIOUS23,NEXT23 };
static int db_state23(void){
    int n=read23(db_path23(),verify23,sizeof tx23.next);
    if(n<=0)return n;
    if(n==(int)tx23.new_size&&!memcmp(verify23,tx23.next,n))return NEXT23;
    if(n==(int)tx23.old_size&&!memcmp(verify23,tx23.previous,n))return PREVIOUS23;
    return -1;
}
/* Only the inactive, signed database cache is replaced. The other cache,
 * offline DB and monotonic release-manifest serial stay intact. */
static int db_swap23(int forward){
    int before=db_state23();
    if(before<0||(forward&&before!=(tx23.old_size?PREVIOUS23:MISSING23)))return 0;
    int after=forward?NEXT23:tx23.old_size?PREVIOUS23:MISSING23;
    if(before==after)return 1;
    const char *path=db_path23();
    char tmp[56];
    if(after&&!put_temp23(tmp,forward?tx23.next:tx23.previous,
                          forward?tx23.new_size:tx23.old_size))return 0;
    if(before&&f_unlink(path)!=FR_OK)return 0;
    if(after&&f_rename(tmp,path)!=FR_OK)return 0;
    return db_state23()==after;
}
static int inspect23(int op){
    if(tx23.mask&8){
        int state=db_state23();
        if(state<0||(op!=CHECK_AUTO23&&(state!=NEXT23||revision9()!=word12(tx23.next+4))))return 0;
    }
    for(unsigned i=0;i<3;i++)if(tx23.mask&(1u<<i)){
        if(!op23[i](op,tx23.apps+i,NULL,0,0))return 0;
    }
    return 1;
}
int batch_backup23(void){
    return load_tx23(TX_ACTIVE23)==0&&load_tx23(TX_DONE23)==1&&inspect23(HAS23);
}
/* Called before the individual boot-time recovery routines. Preflight all
 * files before undoing any. Resume reverse-order undo after any interruption. */
int batch_recover23(int manual){
    int active=load_tx23(TX_ACTIVE23);
    if(active<0||(active&&manual))return -1;
    if(manual){
        int done=load_tx23(TX_DONE23);
        if(done<=0)return done;
        if(!inspect23(CHECK_MANUAL23)||f_rename(TX_DONE23,TX_ACTIVE23)!=FR_OK)return -1;
    }else{
        if(!active)return 0;
        if(!inspect23(CHECK_AUTO23))return -1;
    }
    if((tx23.mask&8)&&!db_swap23(0))return -1;
    for(int k=2;k>=0;k--){
        unsigned i=order12[k];
        if((tx23.mask&(1u<<i))&&!op23[i](UNDO23,tx23.apps+i,NULL,0,0))return -1;
    }
    if(tx23.mask&4)self_version12(tx23.old_gui);
    return f_unlink(TX_ACTIVE23)==FR_OK?1:-1;
}
/* Header and all component backups must be complete and verified before
 * activating the first component. The caller performs automatic recovery
 * whenever this returns false after publishing TX_ACTIVE23. */
static int publish23(void){
    char tmp[56];
    tx23.check=checksum23(&tx23);
    return valid_tx23(&tx23)&&put_temp23(tmp,&tx23,sizeof tx23)&&
           f_rename(tmp,TX_ACTIVE23)==FR_OK&&load_tx23(TX_ACTIVE23)==1;
}
static int finish23(void){
    int n=read23(TX_DONE23,verify23,sizeof tx23);
    if(n&&(n!=sizeof tx23||!valid_tx23(&readback23.header)||
           f_unlink(TX_DONE23)!=FR_OK))return 0;
    return f_rename(TX_ACTIVE23,TX_DONE23)==FR_OK;
}
static const char *resources23(unsigned mask){
    int soc=0,charging=0;
    if(max17050_get_property(MAX17050_RepSOC,&soc)||soc<0||soc>100*256+255)
        return "无法确认电量，已暂停安装。请检查电池。";
    if(soc<20*256&&(soc<10*256||bq24193_get_property(BQ24193_ChargeStatus,&charging)||
                    (charging!=1&&charging!=2)))
        return "电量不足，请充电至 20% 后重试。";
    FATFS *fs=NULL;DWORD free_clusters=0;
    if(f_getfree("",&free_clusters,&fs)!=FR_OK||!fs||!fs->csize)
        return "无法确认 SD 卡剩余空间，已暂停安装。";
    unsigned long long cluster=(unsigned long long)fs->csize*FF_MIN_SS;
    unsigned long long need=1024*1024+8*cluster;
    for(unsigned i=0;i<3;i++)if(mask&(1u<<i)){
        int bytes=op23[i](PLAN23,NULL,storage12(i),word12(entry12(i)+4),0);
        if(bytes<=0)return "无法读取安装包或备份文件，请检查 SD 卡。";
        need+=(unsigned)bytes+(i==2?10:42)*cluster;
    }
    if(need>free_clusters*cluster){
        static char warning[125];
        s_printf(warning,"SD 卡空间不足，安装及备份需约 %d MB。",(unsigned)((need+1048575)>>20));
        return warning;
    }
    return NULL;
}
#undef verify23
