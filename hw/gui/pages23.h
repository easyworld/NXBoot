/* UI-only code. The menu never starts a network request during countdown. */
static lv_obj_t *count_label23,*count_bar23,*reminder_label23;
static unsigned start23,last_second23,notice_start23;
static int counting23,notice23,attempted23;
static unsigned selection_page23,focus23;
static void choose23(void);
void foreground_notice23(void){
    if(bad_settings23||!prefs23.days||rescue_boot23())return;
    attempted23=1;
    Prefs23 p=prefs23;p.checked=notice_now23();
    if(p.checked&&p.checked!=prefs23.checked)persist23(p);
}
static void show_updates23(void){
    unsigned n=0;
    for(unsigned i=0;i<4;i++){
        unsigned v=installed11(i);
        if(v&&latest10(i)>v)n++;
    }
    char line[130];
    if(n)s_printf(line,"上次检查发现 %d 项新版本，点此检查并更新",n);
    else strcpy(line,"自动检查并更新 SD 卡上的软件，不升级主机系统");
    lv_label_set_text(reminder_label23,line);
}
static void leave_start23(void){
    counting23=0;
    if(notice23==2)notice_stop23();
    notice23=0;
}
static void reminder23(lv_obj_t*b){
    /* row11 adds the trailing arrow last. */
    reminder_label23=lv_obj_get_child(b,lv_obj_get_child(b,NULL));
    show_updates23();
    if(bad_settings23||!prefs23.days||attempted23||!due23(notice_now23(),prefs23.checked,prefs23.days))return;
    notice23=1;notice_start23=get_tmr_ms();
    gui_on_leave(leave_start23);
}
int launch_input23(int pressed){
    if(!pressed)return 0;
    if(counting23){counting23=0;gui_show(gui_launcher);return 1;}
    if(notice23){leave_start23();show_updates23();}
    return 0;
}
void launch_tick23(void){
    unsigned now=get_tmr_ms();
    if(counting23){
        unsigned elapsed=now-start23,limit_ms=1000*prefs23.seconds;
        if(elapsed>=limit_ms){
            counting23=0;
            const Destination23 *d=preferred23();
            unsigned id;
            if(!resolve23(d,&id)){gui_show(gui_launcher);return;}
            pending=d->kind;choice=id;
            if(pending==2)slot[2]=targets[choice].index;
            confirm(NULL,"启动");
            gui_show(gui_launcher); /* a failed hand-off must not loop */
            return;
        }
        unsigned remaining=(limit_ms-elapsed+999)/1000;
        if(last_second23!=remaining){
            char line[60];s_printf(line,"%d 秒后启动",remaining);
            lv_label_set_text(count_label23,line);
            lv_obj_align(count_label23,NULL,LV_ALIGN_IN_TOP_MID,0,348);
            last_second23=remaining;
        }
        lv_bar_set_value(count_bar23,100-(elapsed*100)/limit_ms);
        return;
    }
    if(!notice23)return;
    if(notice23==1){
        if(now-notice_start23<1800)return;
        attempted23=1;notice23=2;
        lv_label_set_text(reminder_label23,"正在后台检查版本，选择系统可随时停止");
    }
    int rc=notice_poll23();
    if(!rc)return;
    leave_start23();
    if(rc>0){
        foreground_notice23();
    }
    show_updates23();
}
static void startup23(void){
    const Destination23*d=preferred23();
    lv_obj_t*w=page8("NX Boot",0);gui_on_leave(leave_start23);
    txt8(w,&gui_icons_100,MINT8,d->kind==2?ICON_SDCARD:d->kind==1?ICON_CHIP:ICON_SHIELD,-1,134);
    char line[136];
    if(d->kind==2)s_printf(line,"虚拟系统    %s",d->path+7);
    else strcpy(line,names[d->kind]);
    txt8(w,&gui_font_30,GUI_COL_TEXT,line,-1,266);
    count_label23=txt8(w,&gui_font_30,MINT8,"",-1,348);
    count_bar23=lv_bar_create(w,NULL);lv_obj_set_size(count_bar23,650,14);lv_obj_set_pos(count_bar23,315,414);
    lv_bar_set_range(count_bar23,0,100);lv_bar_set_value(count_bar23,100);
    txt8(w,&gui_font_25,DIM8,"轻触屏幕或按音量键，返回首页",-1,482);
    footer8(w,"");
    last_second23=0;counting23=1;start23=get_tmr_ms();
    launch_tick23();gui_refresh_now();start23=get_tmr_ms();
}
static void return_prefs23(void){if(setup_run23)welcome23();else advanced11();}
static void write_option23(Prefs23 p){
    settings_error23=!persist23(p);
    gui_show(preferences_page23);
}
static lv_res_t choose_click23(lv_obj_t*b){
    unsigned row=0;
    while(row<5&&rows8[row]!=b)row++;
    unsigned k=selection_page23+row;
    if(row>=5||k>=3+nt)return LV_RES_OK;
    unsigned kind=k<3?k==2?3:k:2, id=k>=3?k-3:0;
    if(kind){
        const Reason13*r=reason13(kind,kind==2?&targets[id]:NULL);
        if(r->help){lv_label_set_text(msg,r->label);return LV_RES_OK;}
    }
    Prefs23 p=prefs23;p.fixed=destination23(kind,id);p.remember=0;
    if(!kind)p.seconds=0;
    focus23=0;write_option23(p);return LV_RES_INV;
}
static lv_res_t next_list23(lv_obj_t*b){
    if(b==actions[1]&&selection_page23>=5)selection_page23-=5;
    else if(b==actions[2]&&selection_page23+5<nt+3)selection_page23+=5;
    gui_show(choose23);return LV_RES_INV;
}
static void choose23(void){
    lv_obj_t*w=page8("默认系统",0);gui_set_back(preferences_page23);
    char line[140];s_printf(line,"第 %d / %d 页",selection_page23/5+1,(nt+7)/5);
    heading8(w,"选择一个系统",line);
    for(unsigned i=0;i<5&&selection_page23+i<nt+3;i++){
        unsigned k=selection_page23+i,kind=k<3?k==2?3:k:2;
        const Target*t=k>=3?&targets[k-3]:NULL;
        const Reason13*r=kind?reason13(kind,t):NULL;
        lv_obj_t*b=rows8[i]=key8(w,52,148+i*80,1176,70,choose_click23);
        if(t)s_printf(line,"虚拟系统    %s",t->path+7);else strcpy(line,kind?names[kind]:"不设置");
        txt8(b,&gui_font_25,GUI_COL_TEXT,line,26,19);
        txt8(b,&gui_font_20,r&&r->help?GOLD8:MINT8,r?r->label:"关闭自动启动",892,22);
    }
    footer8(w,"虚拟系统仅按指定路径启动。默认目标不可用时会停在首页。");
    if(selection_page23){actions[1]=key8(w,844,574,180,62,next_list23);txt8(actions[1],&gui_font_20,GUI_COL_TEXT,"上一页",-1,17);}
    if(selection_page23+5<nt+3){actions[2]=key8(w,1048,574,180,62,next_list23);txt8(actions[2],&gui_font_20,GUI_COL_TEXT,"下一页",-1,17);}
    lv_group_focus_obj(rows8[0]);
}
static lv_res_t settings_click23(lv_obj_t*b){
    Prefs23 p=prefs23;
    if(b==actions[0]){selection_page23=0;gui_show(choose23);return LV_RES_INV;}
    if(b==actions[1]){
        unsigned target;
        if(!p.seconds&&!p.remember&&!resolve23(&p.fixed,&target)){
            lv_label_set_text(msg,"请先选择可启动的默认系统，或开启记住上次选择。");return LV_RES_OK;
        }
        p.seconds=p.seconds==0?1:p.seconds==1?3:p.seconds==3?5:p.seconds==5?10:0;focus23=1;
    }else if(b==actions[2]){
        p.remember=!p.remember;
        memset(&p.last,0,sizeof p.last);
        p.seconds=0;focus23=2;
    }else if(b==actions[3]){
        p.days=p.days==0?1:p.days==1?7:0;focus23=3;
    }else return LV_RES_OK;
    write_option23(p);return LV_RES_INV;
}
static void preferences_page23(void){
    lv_obj_t*w=page8("启动设置",0);gui_set_back(return_prefs23);
    int read=preferences23();bad_settings23=read<0;char target[110],delay[40];
    const Destination23*d=preferred23();
    if(!d->kind)strcpy(target,prefs23.remember?"等待下一次手动启动":"不设置");
    else if(d->kind==2)s_printf(target,"虚拟系统    %s",d->path+7);
    else strcpy(target,names[d->kind]);
    if(strlen(target)>39){target[36]=0;strcat(target,"...");}
    if(prefs23.seconds)s_printf(delay,"%d 秒",prefs23.seconds);else strcpy(delay,"关闭");
    heading8(w,"开机时","点按可切换设置，立即保存");
    actions[0]=row11(w,52,160,576,ICON_HOME,"默认系统",target,BLUE8,settings_click23);
    actions[1]=row11(w,652,160,576,ICON_PLAY,"自动启动倒计时",delay,MINT8,settings_click23);
    actions[2]=row11(w,52,295,576,ICON_SAVE,"记住上次选择",prefs23.remember?"开启，跟随上次手动启动的系统":"关闭，使用固定目标",BLUE8,settings_click23);
    actions[3]=row11(w,652,295,576,ICON_WIFI,"后台更新提醒",prefs23.days==7?"每周一次":prefs23.days?"每天一次":"关闭",MINT8,settings_click23);
    txt8(w,&gui_font_20,DIM8,"自动启动时，轻触屏幕或按音量键可取消。切换记忆模式后需重新开启倒计时。",52,452);
    txt8(w,&gui_font_20,DIM8,"后台提醒仅在首页空闲时联网检查版本。不会安装更新，也不会在倒计时期间联网。",52,504);
    footer8(w,!primary_boot23()?"请使用新版 NXBoot.bin 正常启动，自动功能才会生效。":read<0?"记录异常或来自另一台主机，请先备份并检查 nxboot/start.dat。":settings_error23?"设置未保存，仍按原设置启动。请检查 SD 卡。":prefs23.seconds?"请确认默认系统。真实系统的自制模式会使用主机存储。":"倒计时关闭时，每次开机都显示首页。");
    settings_error23=0;lv_group_focus_obj(actions[focus23]);focus23=0;
}
static void finish_setup23(void){
    if(!prefs23.magic)settings_error23=!persist23(prefs23);
    setup_run23=SETUP_NONE23;gui_show(gui_launcher);
}
static lv_res_t wizard_action23(lv_obj_t*b){
    if(b==actions[0])connect_only23(0);
    else if(b==actions[1])gui_show(preferences_page23);
    else if(b==actions[2])return basic11(b);
    else finish_setup23();
    return LV_RES_INV;
}
static void welcome23(void){
    read_versions();
    lv_obj_t*w=page8("欢迎使用 NX Boot",0);
    gui_set_back(setup_run23==SETUP_MANUAL23?advanced11:finish_setup23);
    char line[180],ssid[70],stamp[128];int off,z;
    int known=network_info13(ssid,&off,&z,stamp);
    s_printf(line,"SD 卡  %s      Hekate  %s      大气层  %s      虚拟系统  %d 个",
        g_sd_ok?"已就绪":"异常",hkver?"已识别":"未识别",ams?"已识别":"未识别",nt);
    heading8(w,"快速设置","所有步骤都可跳过");
    if(known<=0){
        FILINFO f;
        if(f_stat("nxboot/wlan_fw.bin",&f)!=FR_OK||f_stat("nxboot/wlan_nvram.txt",&f)!=FR_OK)
            known=-2;
    }
    txt8(w,&gui_font_20,DIM8,line,52,147);
    actions[0]=row11(w,52,204,576,ICON_WIFI,"连接 Wi-Fi",known>0?"已保存网络，点此验证连接":"联网验证更新信息，暂不安装",BLUE8,wizard_action23);
    actions[1]=row11(w,652,204,576,ICON_HOME,"默认系统","选择常用系统，设置倒计时",BLUE8,wizard_action23);
    actions[2]=row11(w,52,339,576,ICON_REFRESH,"一键更新","检查并安装可用更新",MINT8,wizard_action23);
    actions[3]=row11(w,652,339,576,ICON_CHECK,"完成设置","进入首页，也可以离线使用",MINT8,wizard_action23);
    txt8(w,&gui_font_20,DIM8,"需要帮助时，可在高级选项中打开诊断与修复。启动器不会升级主机系统。",52,504);
    footer8(w,known==-2?"暂未找到完整无线缓存。可以离线跳过，联网时会检查可用文件。":known<0?"网络记录不可用，可在网络与时间中管理。":"所有设置都可以稍后在高级选项中更改。");
    lv_group_focus_obj(actions[3]);
}
static lv_res_t full_restore23(lv_obj_t*b,const char*text){
    int go=!strcmp(text,"恢复");gui_mbox_close(b);
    if(!go)return LV_RES_INV;
    lv_label_set_text(msg,"正在恢复上次更新，请勿断电。");gui_refresh_now();
    int r=batch_recover23(1);
    lv_label_set_text(msg,r==1?"已恢复。请重新启动 NX Boot。":r?"恢复未完成，请检查 SD 卡并重新启动。":"没有可用的整批备份。");
    if(r<0)recovery=-1;
    return LV_RES_INV;
}
static lv_res_t confirm_restore23(lv_obj_t*b){
    if(recovery<0||batch_backup23()!=1){lv_label_set_text(msg,"没有可用的整批备份。");return LV_RES_OK;}
    static const char*opts[]={"\221取消","\221恢复",""};
    gui_mbox("要撤销上次一键更新吗？\n将恢复该批次修改的组件。\n请保持供电，不要拔卡。",opts,full_restore23);
    return LV_RES_OK;
}
static void restore_page23(void){
    lv_obj_t*w=page8("整批恢复",0);gui_set_back(advanced11);
    int ok=recovery>=0&&batch_backup23()==1;
    heading8(w,"上次一键更新",ok?"可恢复":"暂无整批备份");
    row11(w,52,174,1176,ICON_SHIELD,"恢复上一批更新",ok?"将撤销该批次的更改，点此查看确认提示":"更新后，符合恢复条件的备份会显示在这里",ok?GOLD8:DIM8,confirm_restore23);
    row11(w,52,316,1176,ICON_COGS,"单独管理组件","查看单个组件的备份和恢复选项",BLUE8,manage11);
    footer8(w,"恢复前请保持供电。若文件已被其他程序修改，请先备份 SD 卡。");
}
