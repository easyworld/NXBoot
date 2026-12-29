/* Wireless checks run only in their own screen. The normal Wi-Fi screen's
 * leave hook has stopped transfers before any staging buffer is reused. */
#include "gui.h"
#include "../wifi_mbox.h"
#include "gui_wlanfw.h"
#include "diag_io233.h"

extern const unsigned char cpu_wifi_bin[];
extern const unsigned int cpu_wifi_bin_size;
wifi_issue23_t wifi_issue23;
char wifi_cache_warning23[160];
static lv_obj_t *page233,*feedback233,*progress233;
static gui_screen_fn_t back233;
static lv_task_t *task233;
static unsigned start233;
static bool owned233;
static void results233(void);
static void active233(void);

#define DIM233 GUI_COL_HINT
#define GREEN233 LV_COLOR_HEX(0x59EAC5)
#define GOLD233 LV_COLOR_HEX(0xFFCA80)
#define RED233 LV_COLOR_HEX(0xFF9587)
#define BLUE233 LV_COLOR_HEX(0x87BBFF)
#define INK233 GUI_COL_TEXT

static void put233(int x,int y,const lv_font_t *font,lv_color_t color,const char *text){
    lv_obj_t *l=gui_label(page233,font,color,text);lv_obj_set_pos(l,x,y);
}
static const char *const file_text233[]={
    "正常","未找到","查询失败","同名目录","大小异常","打开失败","读取失败","读取不完整",
    "关闭失败","格式异常","转换失败","未检测"
};
static const char *sd_text233(unsigned n){
    switch(n){
    case 0:return "读写通过";
    case 20:return "无法挂载";
    case 21:return "创建失败";
    case 22:return "写入失败";
    case 23:return "关闭失败";
    case 24:return "读回失败";
    case 25:return "内容不同";
    case 26:return "清理失败";
    case 28:return "恢复模式，未写入";
    case 29:return "文件名已占用";
    default:return "未知";
    }
}
static const char *cache_text233(unsigned n){
    switch(n){
    case 0:return "无线缓存格式通过";
    case 10:return "未找到无线缓存";
    case 11:return "缺少一个缓存文件";
    case 12:return "无法读取无线缓存";
    case 13:return "缓存大小异常";
    case 14:return "缓存格式异常";
    case 15:return "无线配置转换失败";
    case 16:return "文件名被目录占用";
    default:return "缓存未检测";
    }
}
static const char *radio_text233(unsigned n){
    switch(n){
    case 0:return "搜索完成";
    case 1:return "已识别无线芯片";
    case 2:return "搜索完成，未发现网络";
    case 30:return "无线供电或总线初始化失败";
    case 31:return "PCIe 检测未完成";
    case 32:return "无线芯片未确认";
    case 33:return "无线链路不稳定";
    case 34:return "无线处理器启动失败";
    case 35:return "无线处理器异常";
    case 36:return "无线检测超时";
    case 37:return "无线芯片识别失败";
    case 38:return "无线固件加载失败";
    case 39:return "无线通信初始化失败";
    case 40:return "搜索网络失败";
    case 41:return "已停止检测";
    case 42:return "创建无线检测任务失败";
    default:return "尚未检测";
    }
}

static void pcie233(void){
    dx_set("wifi_pcie", DX_WARN, NULL);
    log_silence(true);
    probe_wifi_link_once23();  /* includes the SoC bring-up, even without firmware */
    log_silence(false);
    const dx_finding_t *d=dx_get("wifi_pcie");
    volatile cpu_mbox_t *m=(volatile cpu_mbox_t *)CPU_MBOX_ADDR;
    if(!g_wifi_brought_up)r233.radio=30;
    else {
        r233.step=m->stage;
        if(!d||m->magic!=CPU_MBOX_MAGIC||m->done!=CPU_MBOX_DONE)r233.radio=31;
        else if(m->port!=1||m->ep_id!=0x43EC14E4u)r233.radio=32;
        else r233.radio=d->sev==DX_PASS?1:33;
    }
    wifi_chip_stop();
}
static void show_pair233(unsigned i,int x,int y){
    for(unsigned j=0;j<2;j++){
        item233 *f=&r233.file[i][j];
        char s[120];
        if(f->bytes)s_printf(s,"%s   %d B",file_text233[f->status],f->bytes);
        else if(f->fr&&f->status!=F_MISSING)s_printf(s,"%s   FR %d",file_text233[f->status],f->fr);
        else strcpy(s,file_text233[f->status]);
        lv_color_t c=f->status==F_OK233?GREEN233:f->status==F_MISSING||f->status==F_SKIP?DIM233:RED233;
        put233(x,y+50*j,&gui_font_20,c,s);
    }
}

static void wipe233(void){
    memset((void*)WIFI_FW_ADDR,0,WIFI_FW_MAX);
    memset((void*)WIFI_NVRAM_ADDR,0,WIFI_NVRAM_MAX);
}

/* Always re-read the pair immediately before an active test. Never update
 * the regular loader's session cache or connect to a remembered network. */
static void inspect233(void){
    begin233(fuse_read_hw_type());
    if(!g_sd_ok||sd_mount()){r233.sd=20;return;}
    r233.card=1;
    if(wifi_diagnostic_write23())check_sd233();else r233.sd=28;
    cache233((unsigned char*)WIFI_FW_ADDR,(unsigned char*)WIFI_NVRAM_ADDR);
}

static void stop233(void){
    if(task233){lv_task_del(task233);task233=NULL;}
    if(!owned233)return;
    wifi_chip_stop();
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    memset((void*)WIFI_MBOX_ADDR,0,sizeof(wifi_mbox_t));
    wipe233();
    gui_clock_fast(true);
    owned233=false;
    r233.ms=get_tmr_ms()-start233;
    if(r233.radio==99)r233.radio=41;
}
static void tick233(void *data){
    (void)data;
    volatile wifi_mbox_t *w=(volatile wifi_mbox_t*)WIFI_MBOX_ADDR;
    volatile cpu_mbox_t *m=(volatile cpu_mbox_t*)CPU_MBOX_ADDR;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    unsigned step=w->magic==WIFI_MBOX_MAGIC?w->step:0;
    if(step!=r233.step){
        char line[128];r233.step=step;
        s_printf(line,"正在检测    %s",wifi_step23(step));
        lv_label_set_text(progress233,line);
    }
    if(w->magic==WIFI_MBOX_MAGIC && w->done==WIFI_MBOX_DONE){
        r233.rc=w->result;
        r233.aps=w->nbss<=WIFI_BSS_MAX?w->nbss:0;
        r233.radio=wifi_scan_result23(step,r233.rc);
        if(!r233.radio&&!r233.aps)r233.radio=2;
    }else if(m->exc_taken==CPU_MBOX_EXC)r233.radio=35;
    else if(get_tmr_ms()-start233>=45000u)r233.radio=36;
    else return;
    stop233();
    gui_show(results233);
}
static void active233(void){
    page233=gui_named_window("无线诊断  /  0.23.3 R4",ICON_LEFT "  停止");
    gui_set_back(results233);
    gui_on_leave(stop233);
    progress233=gui_label(page233,&gui_font_30,GREEN233,"正在检查缓存和无线芯片...");
    lv_obj_set_pos(progress233,56,260);
    put233(56,332,&gui_font_20,DIM233,"检测期间请勿拔卡。搜索网络不会连接路由器或安装更新。");
    gui_refresh_now();
    inspect233();
    start233=get_tmr_ms();
    gui_clock_fast(false);
    if(!r233.chosen){
        pcie233();
        wipe233();
        gui_clock_fast(true);
        r233.ms=get_tmr_ms()-start233;
        gui_show(results233);
        return;
    }
    owned233=true;
#ifdef HAVE_CPU_WIFI
    volatile wifi_mbox_t *w=(volatile wifi_mbox_t*)WIFI_MBOX_ADDR;
    memset((void*)w,0,sizeof *w);
    w->fw_len=r233.file[r233.chosen-1][0].bytes;
    w->nvram_len=r233.packed;
    w->scan_time_ms=12000;
    w->in_magic=WIFI_MBOX_MAGIC;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    log_silence(true);
    const char *err=wifi_cpu0_launch(cpu_wifi_bin,cpu_wifi_bin_size,WIFI_IMG_ADDR);
    log_silence(false);
    if(!err){
        task233=lv_task_create(tick233,100,LV_TASK_PRIO_MID,NULL);
        if(task233)return;
        r233.radio=42;
    }else r233.radio=g_wifi_brought_up?34:30;
#else
    r233.radio=34;
#endif
    stop233();
    gui_show(results233);
}
static lv_res_t action233(lv_obj_t *btn){
    (void)btn;
    gui_show(active233);
    return LV_RES_OK;
}
static lv_res_t export233(lv_obj_t *btn){
    (void)btn;
    unsigned fr=0;
    unsigned c=!wifi_diagnostic_write23()?28:!g_sd_ok||sd_mount()?20:log233(&fr);
    char line[196];
    if(!c)s_printf(line,"已保存    SD:/%s    只需反馈这一份日志",log_name233);
    else s_printf(line,"L%02d    %s    FR %d    请拍下本页反馈",c,sd_text233(c),fr);
    lv_label_set_text(feedback233,line);
    return LV_RES_OK;
}
static void results233(void){
    const wifi_issue23_t *e=&wifi_issue23;
    static char line[LOADER_CAP23+256];
    page233=gui_named_window("无线诊断  /  0.23.3 R4",ICON_LEFT "  返回");
    gui_set_back(back233);
    lv_obj_t *save=gui_win_btn(page233,ICON_SDCARD "  导出日志",export233);
    lv_obj_t *run=gui_win_btn(page233,ICON_WIFI "  检测芯片",action233);
    if(e->code){
        const wifi_detail23_t *d=e->code==WD_RESOURCE?public_detail23(e->resource.detail):NULL;
        if(d)s_printf(line,"上次联网   %s    %s",d->code,d->reason);
        else s_printf(line,"上次联网   W%02d    %s",e->code,wifi_reason23(e->code));
        put233(54,87,&gui_font_30,GOLD233,line);
        if(e->loader_rc)s_printf(line,"rc=%s%d  %s",e->loader_rc<0?"-":"",e->loader_rc<0?0u-(unsigned)e->loader_rc:(unsigned)e->loader_rc,e->loader_error);
        else if(d)s_printf(line,"停止阶段  %s     最后进度  %s     %d ms",d->phase,progress_label23(e->resource.progress),e->elapsed);
        else s_printf(line,"停止阶段    %s      用时 %d ms",wifi_phase23(e->code,e->step),e->elapsed);
        if(wifi_file_stage23(e->code))put233(858,135,&gui_font_20,DIM233,wifi_io_status23(e->io));
    }else{
        put233(54,87,&gui_font_30,INK233,"无线文件与芯片检查");
        strcpy(line,"本次启动尚未记录无线加载错误。下方是独立的检测结果。");
    }
    if(e->code&&e->loader_rc){
        lv_obj_t *error=gui_label(page233,&gui_font_20,DIM233,"");
        lv_label_set_recolor(error,false);
        lv_label_set_long_mode(error,LV_LABEL_LONG_ROLL);
        lv_obj_set_size(error,785,32);
        lv_obj_set_pos(error,54,135);
        lv_label_set_text(error,line);
    }else put233(54,135,&gui_font_20,DIM233,line);
    put233(858,94,&gui_font_20,BLUE233,model233[r233.hw]);
    gui_panel(page233,50,182,1180,177);
    put233(78,197,&gui_font_20,BLUE233,"缓存文件");
    put233(440,197,&gui_font_20,BLUE233,"SD:/nxboot");
    put233(834,197,&gui_font_20,BLUE233,"SD:/hwtest   旧目录");
    put233(78,247,&gui_font_20,INK233,"wlan_fw.bin");
    put233(78,297,&gui_font_20,INK233,"wlan_nvram.txt");
    show_pair233(0,440,247);show_pair233(1,834,247);
    s_printf(line,"C%02d    %s",r233.cache,cache_text233(r233.cache));
    put233(54,390,&gui_font_25,r233.cache?GOLD233:GREEN233,line);
    s_printf(line,"D%02d    SD 卡%s",r233.sd,sd_text233(r233.sd));
    put233(54,445,&gui_font_20,r233.sd?GOLD233:INK233,line);
    if(r233.gui_version)s_printf(line,"SD 卡上的 GUI    %d.%d.%d",r233.gui_version>>24,(r233.gui_version>>16)&255,(r233.gui_version>>8)&255);
    else s_printf(line,"gui.bin 文件头    %s",file_text233[r233.gui.status]);
    put233(54,487,&gui_font_20,DIM233,line);
    s_printf(line,"R%02d    %s",r233.radio,radio_text233(r233.radio));
    put233(640,390,&gui_font_25,r233.radio==99?BLUE233:r233.radio>2?GOLD233:GREEN233,line);
    if(r233.radio==99)strcpy(line,r233.chosen?"点「检测芯片」搜索网络，不会自动连接。":"无可用缓存，只检测 PCIe，不搜索网络。");
    else if(r233.radio==1)strcpy(line,"PCIe 识别通过，没有可用缓存，未搜索网络。");
    else if(r233.radio<3)s_printf(line,"搜索完成    找到 %d 个网络",r233.aps);
    else if(wifi_driver_issue23(r233.rc))s_printf(line,"W%02d    %s",wifi_driver_issue23(r233.rc),wifi_reason23(wifi_driver_issue23(r233.rc)));
    else if(r233.radio==42)strcpy(line,"未能开始检测，请返回重试。");
    else s_printf(line,"检测阶段    %s",r233.chosen?wifi_step23(r233.step):"PCIe 识别");
    put233(640,445,&gui_font_20,INK233,line);
    if(r233.radio!=99){
        s_printf(line,"阶段 %d     结果 %d     用时 %d ms",r233.step,r233.rc,r233.ms);
        put233(640,487,&gui_font_20,DIM233,line);
    }
    gui_panel(page233,50,544,1180,80);
    feedback233=gui_label(page233,&gui_font_20,BLUE233,r233.radio==99 && e->code==WD_RESOURCE?
        "已记录本次失败时的存储状态，可直接导出日志。检测芯片不会重试系统文件读取。":
        r233.radio==99?
        "可先检测芯片，再导出日志。日志不含网络名称、密码、序列号或文件内容。":
        "检测已结束。点「导出日志」保存本次结果和上次联网的加载错误。");
    lv_obj_set_pos(feedback233,76,570);
    lv_group_focus_obj(r233.radio==99 && e->code!=WD_RESOURCE?run:save);
}
static void enter233(void){
    inspect233();
    wipe233();
    results233();
}
void wifi_diagnose23(gui_screen_fn_t back){
    back233=back;
    gui_show(enter233);
}
