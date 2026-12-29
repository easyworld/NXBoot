/* Included once by launcher.c. Only add standard entries at the end of
 * hekate_ipl.ini. Never rewrite a user's entries, change their indices, or
 * change the active emuMMC. A failed compatibility check still blocks boot. */
#define IPL23 "bootloader/hekate_ipl.ini"
#define REPAIR_TXN23 "nxboot/ipl23.txn"
#define IPL_MAX23 16384u
typedef struct {
    u32 magic,slot,oldlen,oldcrc,newlen,newcrc,check;
} RepairRecord23;
static const char *const titles23[]={"[NX Boot - sysMMC]","[NX Boot - emuMMC]","[NX Boot - Stock]"};
static const char *const flags23[]={
    "emummc_force_disable=1\n","emummcforce=1\n","stock=1\nemummc_force_disable=1\n"
};

/* Refuse ambiguous files. In particular, appending must not turn a dangling
 * autoboot index into a working automatic boot target on the next power-on. */
static int append_safe23(const char *data,unsigned size,unsigned add){
    unsigned choices=0,boot=0,boot_seen=0;
    if(!add||add>7||!size||size>IPL_MAX23||memchr(data,0,size))return 0;
    for(unsigned start=0;start<size;){
        unsigned stop=start;
        while(stop<size&&data[stop]!='\n')stop++;
        unsigned n=stop-start;
        const char *p=data+start;start=stop+1;
        if(n&&p[n-1]=='\r')n--;
        if(n>500||memchr(p,'\r',n))return 0;
        if(!n||*p=='#')continue;
        if(*p=='{'){if(p[n-1]!='}')return 0;continue;}
        if(*p=='['){
            if(n<3||p[n-1]!=']'||memchr(p,']',n-1))return 0;
            int config=n==8&&!memcmp(p,"[config]",8);
            if((choices==0)!=config)return 0;
            for(unsigned i=0;i<3;i++)
                if((add&(1u<<i))&&n==strlen(titles23[i])&&!memcmp(p,titles23[i],n))return 0;
            choices++;continue;
        }
        if(!choices||!memchr(p,'=',n))return 0;
        if(choices==1&&n>=9&&!memcmp(p,"autoboot=",9)){
            if(boot_seen++||n<=9||n>12)return 0;
            for(unsigned i=9;i<n;i++){
                if(p[i]<'0'||p[i]>'9')return 0;
                boot=10*boot+p[i]-'0';
            }
        }
    }
    return choices&&boot<choices&&choices+(add&1)+((add>>1)&1)+(add>>2)<=256;
}

static unsigned compose23(char *data,unsigned old,unsigned add){
    if(!add||add>7)return 0;
    if(old){
        if(!append_safe23(data,old,add))return 0;
        data[old]=0;
    }else strcpy(data,"[config]\nautoboot=0\n");
    for(unsigned i=0;i<3;i++)if(add&(1u<<i)){
        strcat(data,"\n");strcat(data,titles23[i]);
        strcat(data,"\nfss0=atmosphere/package3\n");strcat(data,flags23[i]);
    }
    return strlen(data);
}

static int repair_match23(const char *path,unsigned n,unsigned crc){
    FILINFO info;
    if(!n||n>IPL_MAX23+384||f_stat(path,&info)!=FR_OK||(info.fattrib&AM_DIR)||info.fsize!=n)return 0;
    u8 *data=malloc(n);if(!data)return 0;
    int ok=read_at(path,0,data,n)&&crc32_calc(0,data,n)==crc;
    free(data);return ok;
}
static int create_repair23(const char *p,const void*data,unsigned n){
    FIL f;UINT written=0;
    if(f_open(&f,p,FA_CREATE_NEW|FA_WRITE)!=FR_OK)return 0;
    int ok=f_write(&f,data,n,&written)==FR_OK&&written==n;
    return f_close(&f)==FR_OK&&ok&&repair_match23(p,n,crc32_calc(0,data,n));
}
static int repair_recover23(void){
    int state=state14(REPAIR_TXN23);
    if(!state)return 0;
    RepairRecord23 r;
    FILINFO info;
    if(state!=1||f_stat(REPAIR_TXN23,&info)!=FR_OK||info.fsize!=sizeof r||
       !read_at(REPAIR_TXN23,0,&r,sizeof r)||r.magic!=0x314c5049u||r.slot>=32||
       !r.oldlen||r.oldlen>IPL_MAX23||r.newlen<=r.oldlen||r.newlen>r.oldlen+384||
       r.check!=crc32_calc(0,(const u8*)&r,sizeof r-4))return -1;
    char bak[48];s_printf(bak,"nxboot/ipl23-%d.bak",r.slot);
    if(f_stat(IPL23,&info)==FR_NO_FILE){
        if(!repair_match23(bak,r.oldlen,r.oldcrc)||f_rename(bak,IPL23)!=FR_OK)return -1;
    }
    if(!repair_match23(IPL23,r.oldlen,r.oldcrc)&&
       !(repair_match23(IPL23,r.newlen,r.newcrc)&&repair_match23(bak,r.oldlen,r.oldcrc)))return -1;
    return f_unlink(REPAIR_TXN23)==FR_OK?1:-1;
}

/* A preview is pinned to the exact bytes and a vacant backup slot. Confirm
 * reconstructs the plan from disk. All paths come from this fixed namespace. */
static int plan_repair23(RepairRecord23 *r,unsigned add,char *data){
    FILINFO info;
    if(state14(REPAIR_TXN23)!=0)return 0;
    memset(r,0,sizeof *r);r->magic=0x314c5049u;
    FRESULT rc=f_stat(IPL23,&info);
    if(rc==FR_OK){
        if(!info.fsize||info.fsize>IPL_MAX23||(info.fattrib&(AM_DIR|AM_RDO|AM_HID|AM_SYS)))return 0;
        r->oldlen=info.fsize;
        if(!read_at(IPL23,0,data,r->oldlen))return 0;
        r->oldcrc=crc32_calc(0,(const u8*)data,r->oldlen);
    }else if(rc!=FR_NO_FILE)return 0;
    r->newlen=compose23(data,r->oldlen,add);
    if(!r->newlen||r->newlen>IPL_MAX23+384)return 0;
    r->newcrc=crc32_calc(0,(const u8*)data,r->newlen);
    char path[48];unsigned i;
    for(i=0;i<32;i++){
        s_printf(path,"nxboot/ipl23-%d.bak",i);if(state14(path))continue;
        s_printf(path,"nxboot/ipl23-%d.tmp",i);if(state14(path))continue;
        s_printf(path,"nxboot/ipl23-%d.jrn",i);if(!state14(path))break;
    }
    if(i==32)return 0;
    r->slot=i;r->check=crc32_calc(0,(const u8*)r,sizeof *r-4);
    return 1;
}
static int apply_repair23(const RepairRecord23 *preview,unsigned add,char *data){
    RepairRecord23 r;
    if(!plan_repair23(&r,add,data)||memcmp(&r,preview,sizeof r))return 0;
    char tmp[48],bak[48],jrn[48];
    s_printf(tmp,"nxboot/ipl23-%d.tmp",r.slot);
    s_printf(bak,"nxboot/ipl23-%d.bak",r.slot);
    s_printf(jrn,"nxboot/ipl23-%d.jrn",r.slot);
    if(!create_repair23(tmp,data,r.newlen))return 0;
    if(r.oldlen){
        if(!create_repair23(jrn,&r,sizeof r)||f_rename(jrn,REPAIR_TXN23)!=FR_OK)return 0;
        if(!repair_match23(IPL23,r.oldlen,r.oldcrc)||f_rename(IPL23,bak)!=FR_OK||
           !repair_match23(bak,r.oldlen,r.oldcrc)){
            repair_recover23();return 0;
        }
    }
    int ok=f_rename(tmp,IPL23)==FR_OK&&repair_match23(IPL23,r.newlen,r.newcrc);
    if(r.oldlen&&repair_recover23()!=1)return 0;
    return ok;
}

#ifndef MAINTENANCE_TEST23
static RepairRecord23 preview23;
static unsigned repair_mask23;
static int repair_result23;
static unsigned needed23(void){
    if(recovery<0||!hkver||!ams||!limit||config13==1)return 0;
    unsigned add=(!slot[1]?1:0)|(!slot[3]?4:0);
    for(unsigned i=0;i<nt;i++)if(targets[i].hos.lo&&!targets[i].index)add|=2;
    return add;
}
static lv_res_t confirm_repair23(lv_obj_t*b,const char*t){
    int go=!strcmp(t,"补全");gui_mbox_close(b);
    if(!go)return LV_RES_INV;
    read_versions();
    char *data=malloc(IPL_MAX23+385);
    int ok=data&&repair_mask23==needed23()&&apply_repair23(&preview23,repair_mask23,data);
    free(data);
    repair_result23=ok?1:-1;
    gui_show(diagnose_page23);
    return LV_RES_INV;
}
static lv_res_t preview_repair23(lv_obj_t*b){
    (void)b;
    read_versions();repair_mask23=needed23();
    if(!repair_mask23){
        lv_label_set_text(msg,recovery<0?"请检查 SD 卡并重启。":!hkver||!ams||!limit?
            "请先在单项更新中安装缺失的组件。":config13==1?
            "配置格式异常，请在电脑上核对 bootloader/hekate_ipl.ini。":"没有可补全的启动项。");
        return LV_RES_OK;
    }
    char *data=malloc(IPL_MAX23+385);
    int safe=data&&plan_repair23(&preview23,repair_mask23,data);
    free(data);
    if(!safe){lv_label_set_text(msg,"无法安全补全，请在电脑上检查启动配置和备份文件。");return LV_RES_OK;}
    char note[420],save[110];
    if(preview23.oldlen)s_printf(save,"原配置备份到 nxboot/ipl23-%d.bak",preview23.slot);
    else strcpy(save,"创建配置，关闭自动启动");
    s_printf(note,"补全 bootloader/hekate_ipl.ini？\n新增  %s%s%s\n%s\n不更改已有启动项或版本检查。\n操作期间请勿断电。",
        repair_mask23&1?"真实系统  ":"",repair_mask23&2?"虚拟系统  ":"",repair_mask23&4?"原版系统":"",save);
    static const char*opts[]={"\221取消","\221补全",""};
    gui_mbox(note,opts,confirm_repair23);return LV_RES_OK;
}
static int focus_wireless23;
int wifi_diagnostic_write23(void){ return recovery>=0 && !rescue_boot23(); }
static lv_res_t open_wireless23(lv_obj_t *btn){
    (void)btn;
    focus_wireless23=1;
    wifi_diagnose23(diagnose_page23);
    return LV_RES_OK;
}
static void diagnose_page23(void){
    read_versions();
    lv_obj_t*w=page8("诊断与修复",0);gui_set_back(advanced11);
    const Reason13 *sys=reason13(1,NULL),*stock=reason13(3,NULL),*emu=reason13(2,nt?targets:NULL);
    unsigned ready=0;char many[88],v[115],a[32],h[32];
    for(unsigned i=0;i<nt;i++)if(!reason13(2,targets+i)->help)ready++;
    s_printf(many,"%d / %d 个可启动",ready,nt);
    format11(a,ams);format11(h,hkver);s_printf(v,"AMS %s     /     Hekate %s",a,h);
    heading8(w,"启动检查",v);
    txt8(w,&gui_font_20,DIM8,"虚拟系统",52,157);
    txt8(w,&gui_font_20,DIM8,"真实系统",452,157);
    txt8(w,&gui_font_20,DIM8,"原版系统",852,157);
    txt8(w,&gui_font_25,ready&&ready==nt?MINT8:GOLD8,nt>1?many:emu->label,52,194);
    txt8(w,&gui_font_25,sys->help?GOLD8:MINT8,sys->label,452,194);
    txt8(w,&gui_font_25,stock->help?GOLD8:MINT8,stock->label,852,194);
    lv_obj_t*update=row11(w,52,263,576,ICON_REFRESH,"一键更新","检查兼容性数据并更新已安装的软件",MINT8,basic11);
    lv_obj_t*install=row11(w,652,263,576,ICON_COGS,"单项维护","安装缺少的组件或恢复备份",BLUE8,manage11);
    unsigned add=needed23();
    lv_obj_t*repair=row11(w,52,399,576,ICON_WRENCH,"补全启动项",add?"预览新增项目，确认后写入":"查看是否可以安全补全",add?GOLD8:DIM8,preview_repair23);
    actions[0]=row11(w,652,399,576,ICON_HOME,"打开 Hekate","检查虚拟系统和启动设置",BLUE8,ask);
    if(nt)gui_win_btn(w,ICON_SDCARD "  虚拟系统详情",detail_page11);
    lv_obj_t *wireless=gui_win_btn(w,ICON_WIFI "  无线诊断",open_wireless23);
    footer8(w,config13==1?"配置格式异常，请先检查 bootloader/hekate_ipl.ini。":
        !hkver||!ams?"有组件未识别，请在单项维护中检查或重新安装。":
        add?"缺少启动项。补全后仍需通过兼容性检查。":
        !nt?"未发现虚拟系统。可在 Hekate 中检查 SD 卡上的虚拟系统。":
        ready==nt&&!sys->help&&!stock->help?"启动检查通过。请按需选择维护操作。":
        "未知版本不会自动放行。请先更新兼容性数据再检查。");
    if(repair_result23){
        if(repair_result23<0||recovery<0||config13!=2||(needed23()&repair_mask23)){
            lv_label_set_text(msg,"未能确认修复结果。请检查 SD 卡和启动配置，保留所有备份。");
        }else{
            char line[160];
            if(preview23.oldlen)s_printf(line,"已补全启动项。上次启动配置保存在 nxboot/ipl23-%d.bak。",preview23.slot);
            else strcpy(line,"已创建启动配置。请核对各系统的兼容状态。");
            lv_label_set_text(msg,line);
        }
        repair_result23=0;
    }
    lv_group_focus_obj(focus_wireless23?wireless:!hkver||!ams?install:add?repair:update);
    focus_wireless23=0;
}
#endif
