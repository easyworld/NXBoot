/* Included once from launcher.c. */
extern int legacy_gui14(void);
static int state14(const char *p){
    FILINFO fi;FRESULT r=f_stat(p,&fi);
    if(r==FR_NO_FILE||r==FR_NO_PATH)return 0;
    return r==FR_OK&&!(fi.fattrib&AM_DIR)?1:-1;
}
static int move14(const char *name){
    char old[48],now[48];
    s_printf(old,"nxwifi/%s",name);
    s_printf(now,"nxboot/%s",name);
    if(state14(now)==1)return 1;
    int source=state14(old);
    return source==0||(source==1&&f_rename(old,now)==FR_OK);
}
/* Preferences/profile updates commit via .dat. Only recover .old if no
 * live file exists. Never promote an uncommitted .new on either card. */
static int saved14(const char *primary,const char *backup){
    char p[48];s_printf(p,"nxboot/%s",primary);
    if(state14(p))return state14(p)==1;
    s_printf(p,"nxboot/%s",backup);
    if(state14(p))return state14(p)==1;
    s_printf(p,"nxwifi/%s",primary);
    return move14(state14(p)?primary:backup);
}
static void migrate14(void){
    static const char *const files[]={
        "compat.db","cacheA.db","cacheB.db","indexA.bin","indexB.bin",
        "stable7.part","hekate9.part","self10.part","clockA.dat","clockB.dat","nyxclock.txn"
    };
    FILINFO fi;
    FRESULT r=f_stat("nxboot",&fi);
    if(r==FR_NO_FILE||r==FR_NO_PATH){
        if(f_mkdir("nxboot")!=FR_OK)return;
    }else if(r!=FR_OK||!(fi.fattrib&AM_DIR))return;
    if(f_stat("nxwifi",&fi)!=FR_OK||!(fi.fattrib&AM_DIR))return;
    for(unsigned i=0;i<sizeof files/sizeof files[0];i++)move14(files[i]);
    if(saved14("prefs.dat","prefs.old"))saved14("wifi.dat","wifi.old");
}
