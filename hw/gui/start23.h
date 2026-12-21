/* Preferences refer to a validated Hekate entry, never a menu position alone.
 * A torn or foreign record must fail closed. Do not resume an old countdown. */
#define START_PATH23 "nxboot/start.dat"
#define START_MAGIC23 0x3153424eu
typedef struct {
    u32 kind, media, base, index;
    char path[56], label[48], id[8];
} Destination23;
typedef struct {
    u32 magic, device, seconds, remember, days, checked;
    Destination23 fixed, last;
    u32 crc;
} Prefs23;
static Prefs23 prefs23;
extern unsigned board13(void);
static int valid_dest23(const Destination23 *d){
    if(d->kind>3||d->path[55]||d->label[47]||d->id[7])return 0;
    if(!d->kind)return 1;
    if(!d->index||d->index>255)return 0;
    if(d->kind!=2)return d->media==MEDIA_SYS&&!d->base&&!*d->path&&!*d->id;
    return ((d->media==MEDIA_RAW&&d->base)||(d->media==MEDIA_FILE&&!d->base))&&
           !strncmp(d->path,"emuMMC/",7)&&safe9(d->path+7);
}
static int valid_prefs23(const Prefs23 *p){
    return p->magic==START_MAGIC23&&p->device==board13()&&p->remember<=1&&
      (p->seconds==0||p->seconds==1||p->seconds==3||p->seconds==5||p->seconds==10)&&
      (p->days==0||p->days==1||p->days==7)&&valid_dest23(&p->fixed)&&valid_dest23(&p->last)&&
      p->crc==crc32_calc(0,(const u8*)p,sizeof *p-4);
}
#define START_TMP23 "nxboot/start.new"
#define START_OLD23 "nxboot/start.old"
static int prefs_file23(const char *path,Prefs23 *out){
    FILINFO info;
    FRESULT r=f_stat(path,&info);
    if(r==FR_NO_FILE)return 0;
    Prefs23 p;
    if(r!=FR_OK||info.fsize!=sizeof p||!read_at(path,0,&p,sizeof p)||!valid_prefs23(&p))return -1;
    *out=p;return 1;
}
static int preferences23(void){
    memset(&prefs23,0,sizeof prefs23);
    if(!g_sd_ok||sd_mount())return -1;
    int active=prefs_file23(START_PATH23,&prefs23);
    Prefs23 other;
    /* The .dat rename is the commit point. Never promote .new on reboot.
     * Retain an interrupted user's preference, but do not auto-start. */
    if(!active&&prefs_file23(START_OLD23,&other)==1){
        if(f_rename(START_OLD23,START_PATH23)==FR_OK)prefs23=other;
        return -1;
    }
    if(prefs_file23(START_TMP23,&other)!=0||prefs_file23(START_OLD23,&other)!=0)return -1;
    return active;
}
static int persist23(Prefs23 p){
    if(!g_sd_ok||sd_mount())return 0;
    p.device=board13();p.magic=START_MAGIC23;p.crc=crc32_calc(0,(const u8*)&p,sizeof p-4);
    if(!valid_prefs23(&p))return 0;
    Prefs23 copy;
    int active=prefs_file23(START_PATH23,&copy);
    int old=prefs_file23(START_OLD23,&copy),tmp=prefs_file23(START_TMP23,&copy);
    if(active<0||old<0||tmp<0||(!active&&old))return 0;
    if(tmp&&f_unlink(START_TMP23)!=FR_OK)return 0;
    if(old&&f_unlink(START_OLD23)!=FR_OK)return 0;
    FIL f;UINT n;
    if(f_open(&f,START_TMP23,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return 0;
    int ok=f_write(&f,&p,sizeof p,&n)==FR_OK&&n==sizeof p;
    if(f_close(&f)!=FR_OK||!ok||prefs_file23(START_TMP23,&copy)!=1||memcmp(&p,&copy,sizeof p)){
        f_unlink(START_TMP23);return 0;
    }
    if(active&&f_rename(START_PATH23,START_OLD23)!=FR_OK)return 0;
    if(f_rename(START_TMP23,START_PATH23)!=FR_OK){
        if(active)f_rename(START_OLD23,START_PATH23);
        return 0;
    }
    if(prefs_file23(START_PATH23,&copy)!=1||memcmp(&p,&copy,sizeof p))return 0;
    prefs23=p;
    if(active)f_unlink(START_OLD23);
    return 1;
}
static Destination23 destination23(unsigned kind,unsigned id){
    Destination23 d={0};d.kind=kind;
    if(kind==2&&id<nt){
        Target*t=&targets[id];
        d.media=t->media;d.base=t->base;d.index=t->index;
        strcpy(d.path,t->path);strcpy(d.label,t->label);strcpy(d.id,t->id);
    }else if(kind==1||kind==3){
        d.media=MEDIA_SYS;d.index=slot[kind];strcpy(d.label,picked[kind]);
    }
    return d;
}
static const Destination23 *preferred23(void){
    return prefs23.remember?&prefs23.last:&prefs23.fixed;
}
static int resolve23(const Destination23*d,unsigned *id){
    if(recovery!=0||!d->kind||!valid_dest23(d))return 0;
    for(unsigned i=0;i<(d->kind==2?nt:1);i++){
        Destination23 current=destination23(d->kind,i);
        if(memcmp(d,&current,sizeof current))continue;
        if(reason13(d->kind,d->kind==2?&targets[i]:NULL)->help)return 0;
        *id=i;return 1;
    }
    return 0;
}
static void remember_target23(void){
    if(bad_settings23||!prefs23.remember||pending<1||pending>3)return;
    Prefs23 p=prefs23;
    p.last=destination23(pending,choice);
    if(memcmp(&prefs23.last,&p.last,sizeof p.last))persist23(p);
}
static int due23(unsigned now,unsigned last,unsigned days){
    return (days==1||days==7)&&now&&(!last||now<last||now-last>=days*86400u);
}
