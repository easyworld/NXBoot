/* Included once from launcher.c. Deletions do not use directory walking,
 * globs or user-supplied file names. Verify every item again after consent. */
#ifndef MAINTENANCE_TEST23
#include "cat10.h"
#endif
typedef struct {
    char path[64];
    unsigned size;
    u8 digest[32];
} Disposable23;
typedef struct {
    unsigned count,total;
    Disposable23 items[3];
} CacheSet23;
static const char *const parts23[]={"nxboot/stable7.part","nxboot/hekate9.part","nxboot/self10.part"};
static const char *const cache_keys23[]={"nxboot/indexA.bin","nxboot/indexB.bin"};
static const char *const stems23[]={"ams","hekate","nxboot"};

/* Only files matching the downloader's fixed names, tag and reserved area
 * count as checkpoints. The UI offers a separate confirmation for them. */
static void partials23(CacheSet23 *out){
    memset(out,0,sizeof *out);
    for(unsigned i=0;i<3;i++){
        const char *p=parts23[i];FILINFO info;u8 header[64],zero[32]={0};
        if(f_stat(p,&info)!=FR_OK||(info.fattrib&(AM_DIR|AM_SYS|AM_HID|AM_RDO))||
           info.fsize<64||info.fsize>=8388608+64||!read_at(p,0,header,64)||
           memcmp(header,"NXWIFI7",8)||memcmp(header+40,zero,24)||!memcmp(header+8,zero,32))continue;
        Disposable23 *it=&out->items[out->count++];
        strcpy(it->path,p);memcpy(it->digest,header+8,32);
        out->total+=it->size=info.fsize;
    }
}

/* Limit cleanup to the ZIP of the installed release, matched to an
 * authenticated cached catalog. A same-name personal ZIP is left alone. */
static void packages23(CacheSet23 *out){
    memset(out,0,sizeof *out);
    /* BDK_MALLOC_NO_DEFRAG does not recycle freed blocks. Reuse one
     * allocation even when the storage page is opened repeatedly. */
    static u8 catalog[5120];
    static u8 *data;
    unsigned seen=0;
    for(unsigned k=0;k<2;k++){
        FILINFO info;
        const char *index=cache_keys23[k];
        if(f_stat(index,&info)!=FR_OK||(info.fattrib&AM_DIR)||info.fsize<1080||info.fsize>5120||
           !read_at(index,0,catalog,info.fsize)||!valid10(catalog,info.fsize))continue;
        for(unsigned i=0;i<3;i++){
            const u8 *entry=catalog+16+296*i;
            unsigned v=get32le(entry),size=get32le(entry+4);
            if((seen&(1u<<i))||!v||v!=installed11(i==2?3:i)||!size||size>8388608)continue;
            char p[64];
            s_printf(p,"nxboot/%s-%d.%d.%d.zip",stems23[i],v>>24,(v>>16)&255,(v>>8)&255);
            if(f_stat(p,&info)!=FR_OK||(info.fattrib&(AM_DIR|AM_HID|AM_SYS|AM_RDO))||info.fsize!=size)continue;
            u8 sha[32] __attribute__((aligned(16)));
            if(!data)data=malloc(8388608);
            if(!data)continue;
            int ok=read_at(p,0,data,size)&&!se_sha_hash_256_oneshot(sha,data,size)&&!memcmp(sha,entry+8,32);
            if(!ok)continue;
            Disposable23 *it=&out->items[out->count++];
            strcpy(it->path,p);memcpy(it->digest,sha,32);
            out->total+=it->size=size;seen|=1u<<i;
        }
    }
}
static int clear_set23(const CacheSet23 *approved,int partial){
    CacheSet23 verify;
    if(!approved->count||approved->count>3||recovery<0||!g_sd_ok||sd_mount())return 0;
    if(partial)partials23(&verify);else packages23(&verify);
    if(memcmp(&verify,approved,sizeof verify))return 0;
    for(unsigned i=0;i<verify.count;i++)if(f_unlink(verify.items[i].path)!=FR_OK)return 0;
    return 1;
}

/* An optional filesystem round trip, not a raw device benchmark. An
 * existing name always wins. Do not truncate it, even on a failed run. */
#define PROBE_PATH23 "nxboot/probe23.tmp"
#define PROBE_LEN23 (256u*1024u)
static int probe_storage23(unsigned *write_us,unsigned *read_us){
    static u8 *data;
    FIL f;UINT written=0;
    if(recovery<0||!g_sd_ok||sd_mount()||state14(PROBE_PATH23)!=0)return 0;
    if(!data)data=malloc(PROBE_LEN23*2);
    if(!data)return 0;
    for(unsigned i=0;i<PROBE_LEN23;i++)data[i]=(u8)((i>>8)^i^(i>>16));
    unsigned start=get_tmr_us();
    if(f_open(&f,PROBE_PATH23,FA_CREATE_NEW|FA_WRITE)!=FR_OK)return 0;
    int ok=f_write(&f,data,PROBE_LEN23,&written)==FR_OK&&written==PROBE_LEN23;
    if(f_close(&f)!=FR_OK||!ok)return 0;
    *write_us=get_tmr_us()-start;
    start=get_tmr_us();
    memset(data+PROBE_LEN23,0,PROBE_LEN23);
    if(!read_at(PROBE_PATH23,0,data+PROBE_LEN23,PROBE_LEN23))return 0;
    *read_us=get_tmr_us()-start;
    FILINFO info;
    return !memcmp(data,data+PROBE_LEN23,PROBE_LEN23)&&
           f_stat(PROBE_PATH23,&info)==FR_OK&&info.fsize==PROBE_LEN23&&
           !(info.fattrib&(AM_DIR|AM_RDO|AM_HID|AM_SYS))&&f_unlink(PROBE_PATH23)==FR_OK;
}

#ifndef MAINTENANCE_TEST23
static CacheSet23 sets23[2];
static int dropping23,clean_result23;
static void storage_page23(void);
static lv_res_t probe_approved23(lv_obj_t*b,const char*text){
    int go=!strcmp(text,"检测");gui_mbox_close(b);
    if(!go)return LV_RES_INV;
    lv_label_set_text(msg,"正在读写检测，请勿拔卡。");gui_refresh_now();
    unsigned wr=0,rd=0;char note[170];
    if(!probe_storage23(&wr,&rd))
        strcpy(note,"检测未完成，请检查剩余空间和 nxboot/probe23.tmp，已有文件不会覆盖。");
    else if(!wr||!rd)strcpy(note,"读写和内容核对通过。");
    else s_printf(note,"读写通过    读取 %d KiB/s    写入 %d KiB/s    小文件测速仅供参考",256000000u/rd,256000000u/wr);
    lv_label_set_text(msg,note);return LV_RES_INV;
}
static lv_res_t ask_probe23(lv_obj_t*b){
    (void)b;
    if(recovery<0){lv_label_set_text(msg,"请先完成更新恢复。");return LV_RES_OK;}
    static const char*opts[]={"\221取消","\221检测",""};
    gui_mbox("检测 SD 卡文件读写？\n会新建 nxboot/probe23.tmp\n写入 256 KiB，读回核对后删除。\n已有同名文件时取消检测。",opts,probe_approved23);
    return LV_RES_OK;
}
static void gib23(char*s,unsigned mib){
    if(mib<1024)s_printf(s,"%d MiB",mib);
    else s_printf(s,"%d.%d GiB",mib/1024,(mib%1024)*10/1024);
}
static int card_space23(char*s){
    FATFS*fs=NULL;DWORD available=0;
    if(!g_sd_ok||sd_mount()||f_getfree("",&available,&fs)!=FR_OK||!fs||
       !fs->csize||fs->n_fatent<3||available>fs->n_fatent-2){
        strcpy(s,"无法读取 SD 卡容量");return 0;
    }
    unsigned long long unit=(unsigned long long)fs->csize*FF_MIN_SS;
    char a[32],b[32];gib23(a,(available*unit)>>20);gib23(b,((fs->n_fatent-2)*unit)>>20);
    s_printf(s,"可用 %s    /    共 %s",a,b);return 1;
}
static lv_res_t clear_approved23(lv_obj_t*b,const char*text){
    int go=!strcmp(text,"清理");gui_mbox_close(b);if(!go)return LV_RES_INV;
    lv_label_set_text(msg,"正在核对文件，请勿拔卡。");gui_refresh_now();
    clean_result23=clear_set23(&sets23[dropping23],dropping23)?1:-1;
    gui_show(storage_page23);return LV_RES_INV;
}
static lv_res_t clear_preview23(lv_obj_t*b){
    dropping23=b==actions[1];
    CacheSet23 *s=&sets23[dropping23];
    if(recovery<0||!s->count){
        lv_label_set_text(msg,recovery<0?"请先完成更新恢复。":"没有符合条件的文件。");return LV_RES_OK;
    }
    char note[460];
    strcpy(note,dropping23?"放弃以下断点？需要重新下载。":"清理以下已安装版本的下载包？");
    for(unsigned i=0;i<s->count;i++){strcat(note,"\n");strcat(note,s->items[i].path);}
    strcat(note,"\n保留备份和个人设置。");
    static const char *opts[]={"\221取消","\221清理",""};
    gui_mbox(note,opts,clear_approved23);return LV_RES_OK;
}
static void storage_page23(void){
    lv_obj_t*w=page8("SD 卡管理",0);gui_set_back(device_page23);
    gui_win_btn(w,ICON_STORAGE "  读写检测",ask_probe23);
    char space[140],line[140];
    int ok=card_space23(space);
    heading8(w,"下载文件",space);
    txt8(w,&gui_font_20,DIM8,"仅核对 NX Boot 的下载文件。安装备份、虚拟系统和个人配置会保留。",52,158);
    lv_obj_t *progress=txt8(w,&gui_font_20,DIM8,"正在核对文件，请稍候。",52,200);
    gui_refresh_now();
    memset(sets23,0,sizeof sets23);
    if(ok&&recovery>=0){packages23(sets23);partials23(sets23+1);}
    lv_label_set_text(progress,"");
    for(unsigned i=0;i<2;i++){
        CacheSet23*s=&sets23[i];
        s_printf(line,"%d 个文件  /  %d KiB      %s",s->count,(s->total+1023)>>10,
            i?"放弃断点后，下次从头下载":"仅清理与签名清单一致的已安装版本");
        actions[i]=row11(w,52,223+135*i,1176,i?ICON_REFRESH:ICON_ERASER,
            i?"放弃未完成的下载":"清理安装包",line,s->count?(i?GOLD8:BLUE8):DIM8,clear_preview23);
    }
    row11(w,52,493,1176,ICON_SHIELD,"管理更新备份","查看整批恢复和单项恢复选项",BLUE8,restore23);
    msg=txt8(w,&gui_font_20,clean_result23<0||!ok||recovery<0?GOLD8:DIM8,
        clean_result23>0?"已完成清理。":clean_result23<0?"文件已变化或无法删除，请核对剩余文件。":
        !ok||recovery<0?"请检查存储卡，完成恢复后再清理。":"点按项目可查看文件名，确认后清理。",52,620);
    clean_result23=0;
}
static lv_res_t storage_open23(lv_obj_t*b){(void)b;gui_show(storage_page23);return LV_RES_INV;}
static void meter23(lv_obj_t*w,int col,int row,const char*key,const char*value){
    txt8(w,&gui_font_20,DIM8,key,52+600*col,158+48*row);
    txt8(w,&gui_font_20,GUI_COL_TEXT,value,221+600*col,158+48*row);
}
static void device_page23(void){
    lv_obj_t*w=page8("设备与存储",0);gui_set_back(advanced11);
    gui_win_btn(w,ICON_WRENCH "  硬件检测",hw11);
    static const char *const model[]={"Switch  /  Icosa","Switch  /  Iowa","Switch Lite  /  Hoag","Switch OLED  /  Aula"};
    unsigned ht=fuse_read_hw_type();
    char line[150],a[32],h[32];
    format11(a,ams);format11(h,hkver);s_printf(line,"AMS %s    /    Hekate %s",a,h);
    heading8(w,"设备概况",line);
    meter23(w,0,0,"主机型号",ht<4?model[ht]:"未知");
    hos_line15(line,&real15);meter23(w,0,1,"主机系统",line);
    if(g_emmc_ok&&emmc_storage.sec_cnt)gib23(line,emmc_storage.sec_cnt>>11);
    else strcpy(line,"未知");
    meter23(w,0,2,"内置存储",line);
    s_printf(line,"已识别 %d 个",nt);meter23(w,0,3,"虚拟系统",line);
    u16 cpu=tmp451_get_soc_temp(true),pcb=tmp451_get_pcb_temp(true);
    if(cpu&&cpu<127&&pcb&&pcb<127)s_printf(line,"%d C    /    %d C",cpu,pcb);
    else strcpy(line,"未知");
    meter23(w,0,4,"芯片与主板温度",line);
    int full=0,design=0,charge=0,temp=0,volt=0;
    int capacity=!max17050_get_property(MAX17050_FullCAP,&full)&&full>0&&full<10000&&
        !max17050_get_property(MAX17050_DesignCap,&design)&&design>0&&design<10000;
    if(capacity)s_printf(line,"%d%%",full*100/design);else strcpy(line,"未知");
    meter23(w,1,0,"电池健康估算",line);
    if(capacity)s_printf(line,"%d / %d mAh",full,design);else strcpy(line,"未知");
    meter23(w,1,1,"满充与设计容量",line);
    if(!max17050_get_property(MAX17050_RepCap,&charge)&&charge>=0&&charge<10000&&capacity)
        s_printf(line,"%d mAh",charge);else strcpy(line,"未知");
    meter23(w,1,2,"剩余电量",line);
    if(!max17050_get_property(MAX17050_TEMP,&temp)&&temp>0&&temp<1000)
        s_printf(line,"%d.%d C",temp/10,temp%10);else strcpy(line,"未知");
    meter23(w,1,3,"电池温度",line);
    int charging=0;
    if(!max17050_get_property(MAX17050_VCELL,&volt)&&volt>0&&volt<6000){
        const char *charge_state=bq24193_get_property(BQ24193_ChargeStatus,&charging)?"":charging==3?"充电完成":charging?"充电中":"未充电";
        s_printf(line,"%d mV    %s",volt,charge_state);
    }else strcpy(line,"未知");
    meter23(w,1,4,"电池电压",line);
    gui_refresh_now();
    card_space23(line);
    actions[0]=row11(w,52,442,1176,ICON_SDCARD,"SD 卡管理",line,BLUE8,storage_open23);
    footer8(w,"电池健康按满充与设计容量估算。SD 卡容量以当前文件系统为准。");
    lv_group_focus_obj(actions[0]);
}
#endif
