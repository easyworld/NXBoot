/*
 * hwtest GUI - Wi-Fi Scan: the CYW4356 running its real firmware, asked to
 * scan, and the networks it heard; picked from the list, joined.
 *
 * The health check stops at enumeration: the chip's PCIe front end answers.
 * A scan exercises what an orange screen points at - the firmware download
 * over PCIe, the chip's ARM core, its DMA into console memory, the radio -
 * so a chip that only fails under load has a chance to fail here.
 *
 * Three stages, all reported on the left as they go:
 *
 *   1. the firmware and NVRAM out of HOS on the eMMC (gui_wlanfw.c), once
 *      per session: needs sd:/switch/prod.keys from Lockpick_RCM;
 *   2. the health check's PCIe bring-up on the BPMP, then CPU0 released
 *      into the scan image (cpu_wifi/, wifi_mbox.h) with the firmware and
 *      the NVRAM staged in DRAM, and the network to join if one was picked
 *      (or is first in hwtest/hwtest.ini);
 *   3. the BPMP watching the mailbox until CPU0 says done, stalls, or
 *      faults, then the cluster powergated again.
 *
 * Updates target the SD card only. WL_REG_ON is cold-cycled
 * by the bring-up, as on the Wi-Fi pages. Radio Off, in the header while
 * the radio is up, puts the chip, CPU0 and the PCIe root port back
 * (wifi_chip_stop, about 40 mA), and so does leaving the screen after a
 * run. Bluetooth is never touched.
 */
#include "gui.h"
#include <sec/se.h>
#include <rtc/max77620-rtc.h>
#include "../dbgcfg.h"
#include "gui_wlanfw.h"
#include "wlanfw_parse.h"
#include "../wifi_mbox.h"
#include "wifi_timing16.h"
#include "wifi_stage23.h"

#ifdef HAVE_CPU_WIFI
extern const unsigned char cpu_wifi_bin[];
extern const unsigned int cpu_wifi_bin_size;
#endif

#define WIFI_TICK_MS     100
#define WIFI_STALL_MS    18000      /* neither heartbeat moved              */
#define WIFI_CEILING_MS  660000     /* the whole CPU0 run                   */
#define WIFI_SCAN_MS     12000
#define ROWS_MAX         WIFI_BSS_MAX
#define ROW_H            69
#define LIST_Y           (GUI_TOP + 52)

static wlanfw_t s_fw;
static bool     s_fw_ok;
static lv_obj_t *s_btn, *s_off, *s_log, *s_title, *s_info, *s_page;
static lv_obj_t *s_diagnose,*s_failure;
static bool returning23,cache_present23,cache_error23;
static unsigned load_start23,stage_error23;
static unsigned last_public23;
static wifi_io23_t io_start23;
static wifi_io23_t wifi_io_snapshot23(void){
    const u16 *emmc=emmc_get_error_count(),*sd=sd_get_error_count();
    return (wifi_io23_t){
        .emmc_ready=g_emmc_ok && emmc_storage.initialized && emmc_storage.sec_cnt,
        .sd_ready=g_sd_ok && sd_get_card_initialized() && sd_get_card_mounted(),
        .emmc_init=emmc[EMMC_ERROR_INIT_FAIL],.emmc_rw=emmc[EMMC_ERROR_RW_FAIL],
        .sd_init=sd[SD_ERROR_INIT_FAIL],.sd_rw=sd[SD_ERROR_RW_FAIL],
        .retries=sd[SD_ERROR_RW_RETRY]
    };
}
static bool      s_chip_up;             /* powered since last put back   */
static lv_obj_t *s_row[ROWS_MAX], *s_row_name[ROWS_MAX], *s_row_sub[ROWS_MAX];
/* The networks as the rows show them. A copy, not the mailbox: the next
 * run clears that, and a join leaves the list on screen without scanning. */
static wifi_bss_t s_bss[ROWS_MAX];
/* The network picked on screen, and the passphrase typed for it. They
 * win over hwtest.ini's first network for the next run. */
static lv_obj_t *s_pw_bg, *s_pw_ta, *s_pw_kb;
static u8        s_pw_map;              /* 0 lower, 1 upper, 2 symbols   */
static char      s_pick_ssid[33], s_pick_psk[65];
static bool      s_pick_ready;
/* The connection card, over the page while a join runs and after it,
 * showing where it stopped. */
static lv_obj_t *s_cx_bg, *s_cx_card, *s_cx_bar, *s_cx_pct, *s_cx_note;
static lv_obj_t *s_cx_done;
#define CX_N 6
static lv_obj_t *s_cx_label[CX_N], *s_cx_detail[CX_N];
static bool      s_cx_up, s_cx_psk, s_cx_ran;
static lv_task_t *s_task;
static bool     s_running, s_clock_slow;
static u32      s_t0, s_last_move, s_hb, s_stub_hb, s_last_step;
static u32      start_us16;
wifi_timing16_t last_wifi16;
static char     s_logbuf[2048];

static volatile wifi_mbox_t *const W = (volatile wifi_mbox_t *)WIFI_MBOX_ADDR;

static const char *s_step_name[] = {
    "", "starting", "PCIe enumeration",
    "BAR0 and BAR2 assigned", "ChipCommon chip ID", "backplane cores",
    "ARM CR4 halted", "chip watchdog reset", "RAM size",
    "firmware into the chip", "firmware starting",
    "shared RAM", "msgbuf rings", "first ioctls", "radio up", "scanning",
    "joining", "linked", "four-way handshake", "the network", "done"
};

static const char *_step_name(u32 s)
{
    return s < sizeof(s_step_name) / sizeof(s_step_name[0]) ? s_step_name[s] : "?";
}

/* ---- the left column's running log --------------------------------- */

/* The oldest line, gone. False when there is nothing left to drop. */
static bool _log_drop(void)
{
    char *nl = strchr(s_logbuf, '\n');
    if (!nl || !nl[1])
        return false;
    memmove(s_logbuf, nl + 1, strlen(nl + 1) + 1);
    return true;
}

extern int expert11,setup_wifi23;
extern unsigned batch_start23,batch_elapsed23;
extern void foreground_notice23(void);
static void _log(const char *col_hex, const char *icon, const char *text)
{
    if(!expert11 && (!col_hex || strcmp(col_hex,GUI_HEX_FAIL)))return;
    char line[192];
    if (col_hex)
        s_printf(line, "#%s %s#  %s\n", col_hex, icon, text);
    else
        s_printf(line, "%s\n", text);
    u32 add = strlen(line);
    if (add >= sizeof(s_logbuf))
        return;
    while (strlen(s_logbuf) + add >= sizeof(s_logbuf) && _log_drop())
        ;
    strcat(s_logbuf, line);
    lv_label_set_text(s_log, s_logbuf);
    /* Lines wrap, so the height is only known once the text is set: drop
     * the oldest until the block ends above the status bar. */
    while (LIST_Y + lv_obj_get_height(s_log) > GUI_BOTTOM && _log_drop())
        lv_label_set_text(s_log, s_logbuf);
    char u[200];
    s_printf(u, "gui: wifi: %s\n", text);
    gui_uart_puts(u);
}

static void _extract_step(const char *line)
{
    unsigned progress=public_progress23(line);
    if(progress){
        last_public23=progress;
        lv_label_set_text(s_log,progress_label23(progress));
    }
    gui_refresh_now();
}

/* ---- the results ------------------------------------------------------ */

/* One UTF-8 character at src[i]: its code point in *cp, its length as the
 * return value. A byte that is not valid UTF-8 is one character, U+FFFD. */
static u32 _decode(const char *src, u32 max, u32 i, u32 *cp)
{
    u8 c = (u8)src[i];
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    u32 n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 :
            (c & 0xF8) == 0xF0 ? 4 : 1;
    u32 v = n == 1 ? 0xFFFDu : (u32)(c & (0xFFu >> (n + 1)));
    for (u32 k = 1; k < n && i + k < max; k++) {
        u8 cc = (u8)src[i + k];
        if ((cc & 0xC0) != 0x80) {
            n = k;
            v = 0xFFFDu;
            break;
        }
        v = (v << 6) | (cc & 0x3F);
    }
    *cp = v;
    return n;
}

/* The SSID as it is, for the debug console: printable ASCII stands, and
 * everything else becomes \uXXXX (\UXXXXXXXX past the BMP), so a name the
 * screen can only fold - an emoji above all - is still identifiable in
 * the log, exactly, and can be matched against a phone's hotspot name. */
static void _escape(char *dst, const char *src, u32 max)
{
    static const char hex[] = "0123456789ABCDEF";
    u32 o = 0;
    for (u32 i = 0; i < max && src[i]; ) {
        u32 cp;
        i += _decode(src, max, i, &cp);
        if (cp >= 0x20 && cp < 0x7F && cp != '\\') {
            dst[o++] = (char)cp;
            continue;
        }
        dst[o++] = '\\';
        u32 digits = cp > 0xFFFF ? 8 : 4;
        dst[o++] = digits == 8 ? 'U' : 'u';
        for (u32 d = digits; d-- > 0; )
            dst[o++] = hex[(cp >> (4 * d)) & 0xF];
    }
    dst[o] = 0;
}

/* The SSID for a label. The fonts hold printable ASCII only
 * (tools/mkfont.py), and an SSID is arbitrary bytes, UTF-8 in practice:
 * each character becomes one - Latin letters their base letter, the
 * quotes, dashes and spaces a phone puts in a hotspot name their ASCII
 * form, anything else '?'. '#' would start a recolour command, so it goes
 * too. */
static void _sanitize(char *dst, const char *src, u32 max)
{
    u32 o = 0;
    for (u32 i = 0; i < max && src[i]; ) {
        u8 c = (u8)src[i];
        if (c < 0x20 || c == '#') {
            dst[o++] = '?';
            i++;
            continue;
        }
        if (c < 0x7F) {
            dst[o++] = (char)c;
            i++;
            continue;
        }
        u32 cp;
        u32 n = _decode(src, max, i, &cp);
        static const char lat1[] =            /* U+00C0 .. U+00FF */
            "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs"
            "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";
        static const char lata[] =            /* U+0100 .. U+017F */
            "AaAaAa" "CcCcCcCc" "DdDd" "EeEeEeEeEe" "GgGgGgGg" "HhHh"
            "IiIiIiIiIi" "Ii" "Jj" "Kkk" "LlLlLlLlLl" "NnNnNnnNn"
            "OoOoOo" "Oo" "RrRrRr" "SsSsSsSs" "TtTtTt" "UuUuUuUuUuUu"
            "Ww" "YyY" "ZzZzZz" "s";
        char a = '?';
        if (cp >= 0x00C0 && cp <= 0x00FF)
            a = lat1[cp - 0x00C0];
        else if (cp >= 0x0100 && cp <= 0x017F)
            a = lata[cp - 0x0100];
        else switch (cp) {
        case 0x2018: case 0x2019: case 0x02BC: a = '\''; break;
        case 0x201C: case 0x201D:              a = '"';  break;
        case 0x2013: case 0x2014: case 0x2212: a = '-';  break;
        case 0x00A0: case 0x2007: case 0x202F: a = ' ';  break;
        case 0x00DF:                           a = 's';  break;
        default: break;
        }
        dst[o++] = a;
        i += n;
    }
    dst[o] = 0;
}

#include <utils/util.h>
#include "time13.h"
#include "profile13.h"
#include "source14.h"
static int retry15,unreadable15;
static int autoTry13, wantSave13, stored13, clockFlags13, afterAuto13, missing13;
static lv_obj_t *keyInfo13;
static int secured13;
static int havefile13(const char *path){
    FILINFO f;
    return f_stat(path,&f)==FR_OK&&!(f.fattrib&AM_DIR)&&f.fsize;
}
static void return_to_error23(void){
    returning23=true;
    gui_wifi_scan();
}
static lv_res_t details23(lv_obj_t *btn){
    (void)btn;
    if(!s_running && !s_cx_up)wifi_diagnose23(return_to_error23);
    return LV_RES_OK;
}
static void clear_error_view23(void){
    lv_label_set_recolor(s_log,true);
    if(s_failure){
        lv_obj_del(s_failure);
        s_failure=NULL;
        lv_obj_set_hidden(s_page,false);
        lv_obj_set_hidden(s_info,false);
    }
    gui_hide(s_diagnose,true);
}
static void error_steps23(const wifi_issue23_t *e){
    static const char *const rows[]={
        "读取 SD 卡","准备无线文件","准备驱动输入","启动处理器并识别芯片",
        "写入并启动无线固件","初始化无线通信","搜索附近的网络"
    };
    unsigned stop=wifi_row23(e->code,e->step);
    lv_obj_set_hidden(s_page,true);
    lv_obj_set_hidden(s_info,true);
    s_failure=gui_panel(lv_obj_get_parent(s_title),GUI_COL2_X,148,GUI_COL2_W,470);
    for(unsigned i=0;i<sizeof rows/sizeof rows[0];i++){
        lv_color_t color=i<stop?GUI_COL_ACCENT:i==stop?LV_COLOR_HEX(0xFFCA80):GUI_COL_HINT;
        const char *status=i<stop?"已完成":i==stop?"在此停止":"未执行";
        const char *row=rows[i];
        if(i==stop && e->code==WD_RESOURCE)
            row=public_detail23(e->resource.detail)->phase;
        lv_obj_t *label=gui_label(s_failure,&gui_font_25,color,row);
        lv_obj_set_pos(label,32,24+54*i);
        label=gui_label(s_failure,&gui_font_20,color,status);
        lv_obj_set_pos(label,635,29+54*i);
    }
    char note[156];
    if(e->step||e->result)s_printf(note,"用时 %d ms     驱动阶段 %d     结果 %d",e->elapsed,e->step,e->result);
    else s_printf(note,"用时 %d ms     离线启动不受影响",e->elapsed);
    lv_obj_set_pos(gui_label(s_failure,&gui_font_20,GUI_COL_HINT,note),32,414);
}
static void present_error23(void){
    static char line[LOADER_CAP23+512];
    const wifi_issue23_t *e=&wifi_issue23;
    for(unsigned i=0;i<ROWS_MAX;i++)gui_hide(s_row[i],true);
    gui_hide(s_btn,false);
    gui_hide(s_off,true);
    gui_hide(s_diagnose,false);
    const wifi_detail23_t *d=e->code==WD_RESOURCE?public_detail23(e->resource.detail):NULL;
    if(d)s_printf(line,"%s    %s",d->code,d->reason);
    else s_printf(line,"W%02d    %s",e->code,wifi_reason23(e->code));
    lv_label_set_text(s_title,line);
    const char *help=e->code==WD_EMPTY?"未找到无线缓存，也没有可用的系统无线资源。":
        e->code==WD_PAIR||e->code==WD_IO||e->code==WD_CACHE?"请查看两个缓存文件的检测结果。":
        e->code==WD_SD?"请检查 SD 卡。":"可在诊断页重新检测无线芯片。";
    if(d)
        s_printf(line,"停止阶段\n%s\n\n最后记录的进度\n%s\n\n%s\n无线驱动尚未启动。\n\n点「查看诊断」导出日志。",
                 d->phase,progress_label23(e->resource.progress),wifi_io_status23(e->io));
    else s_printf(line,"停止阶段\n%s\n\n%s\n\n点上方「查看诊断」可导出日志。",wifi_phase23(e->code,e->step),help);
    if(e->loader_rc)s_printf(line+strlen(line),"\nrc=%s%d\n%s",e->loader_rc<0?"-":"",e->loader_rc<0?0u-(unsigned)e->loader_rc:(unsigned)e->loader_rc,e->loader_error);
    lv_label_set_recolor(s_log,false);
    lv_label_set_text(s_log,line);
    error_steps23(e);
    lv_group_focus_obj(s_diagnose);
}
static void record_failure23(unsigned code,unsigned step,unsigned result,int rc,char *why,unsigned cap){
    wifi_issue23=(wifi_issue23_t){.code=code,.step=step,.result=result,.elapsed=get_tmr_ms()-load_start23};
    if(rc){
        wifi_issue23.resource.progress=last_public23;
        capture_loader23(&wifi_issue23,rc,why,cap);
        crypto_wipe(why,cap);
        static char uart[LOADER_CAP23+96];
        s_printf(uart,"gui: wifi: W%02d loader_rc=%s%d loader_error=%s\n",
                 code,rc<0?"-":"",rc<0?0u-(unsigned)rc:(unsigned)rc,wifi_issue23.loader_error);
        gui_uart_puts(uart);
    }
    if(wifi_file_stage23(code))wifi_issue23.io=wifi_io_change23(io_start23,wifi_io_snapshot23());
    present_error23();
}
static void load_error23(unsigned code,unsigned step,unsigned result){
    record_failure23(code,step,result,0,NULL,0);
}
/* Observe cache paths only. Preserve the distinction between a missing
 * file and an unreadable card, even if the provider has a generic error. */
static int cache_file23(const char *path,char *note){
    FILINFO f;
    FRESULT fr=f_stat(path,&f);
    if(fr!=FR_OK)s_printf(note,"fr=%d",fr);
    else strcpy(note,(f.fattrib&AM_DIR)?"directory":!f.fsize?"empty":"present");
    if(fr==FR_NO_FILE||fr==FR_NO_PATH)return 0;
    if(fr!=FR_OK){cache_error23=true;return 0;}
    cache_present23=true;
    return !(f.fattrib&AM_DIR)&&f.fsize;
}
static int preflight13(void){
    missing13=0;
    load_start23=get_tmr_ms();
    last_public23=0;
    io_start23=wifi_io_snapshot23();
    cache_present23=cache_error23=false;
    clear_error_view23();
    char why[224],file[4][24];
    if(!g_sd_ok||sd_mount()){
        strcpy(why,g_sd_ok?"preflight: SD mount failed":"preflight: SD not ready");
        record_failure23(WD_SD,0,0,-1,why,sizeof why);return 0;
    }
    int fw=cache_file23("nxboot/wlan_fw.bin",file[0]),nv=cache_file23("nxboot/wlan_nvram.txt",file[1]);
    int oldfw=cache_file23("hwtest/wlan_fw.bin",file[2]),oldnv=cache_file23("hwtest/wlan_nvram.txt",file[3]);
    missing13=!havefile13("switch/prod.keys");
    if(s_fw_ok||(fw&&nv)||(oldfw&&oldnv))return 1;
    if(!fw&&!nv&&!oldfw&&!oldnv&&!missing13)return 1;
    s_printf(why,"preflight: nxboot fw=%s nv=%s | hwtest fw=%s nv=%s | local file %s",
             file[0],file[1],file[2],file[3],missing13?"unavailable":"present");
    record_failure23(cache_error23?WD_IO:cache_present23?WD_PAIR:WD_EMPTY,0,0,-1,why,sizeof why);
    return 0;
}
static int hint_saved16;
static void clear_input13(void){
    crypto_wipe((void*)W->source_token,sizeof W->source_token);
    crypto_wipe((void*)W->join_psk,sizeof W->join_psk);
    crypto_wipe((void*)W->saved_psk13,sizeof W->saved_psk13);
    W->use_saved13=0;
    crypto_wipe(s_pick_psk,sizeof s_pick_psk);
    wantSave13=0;s_pick_ready=false;
}
/* The network is remembered on a confirmed lease, independently of the
 * update. Never clear CPU0's mailbox while it may still be downloading. */
static void save_join15(void){
    if(W->magic!=WIFI_MBOX_MAGIC||!W->join_req||!W->keyed||
       !W->ip_addr||W->net_step<WIFI_NET_BOUND)return;
    if(autoTry13&&W->use_saved13&&!hint_saved16){
        hint_saved16=1;
        remember_ap16((const char*)W->join_ssid,(const u8*)W->join_bssid,W->connected_chanspec16);
    }
    if(!wantSave13)return;
    wantSave13=0;
    stored13=remember13(s_pick_ssid,s_pick_psk)?1:-1;
    if(stored13<0){
        network13_t check;
        if(g_sd_ok&&!sd_mount()&&profile13(&check)<0)stored13=-2;
        crypto_wipe(&check,sizeof check);
    }
    crypto_wipe(s_pick_psk,sizeof s_pick_psk);
    s_pick_ready=false;
}
static void remember_after_join13(void){
    save_join15(); /* Early completion or cancellation between two UI ticks. */
    clear_input13();
}
static int retry_auto15(void){
    if(!autoTry13||!W->join_req||W->ip_addr)return 0;
    unsigned result=W->result;
    /* A DHCP timeout also needs a clean radio association. Repeating a
     * DHCP packet on the same stalled link won't recover that case. */
    if(result!=WIFI_OK&&result!=WIFI_E_JOIN&&result!=WIFI_E_PSK&&result!=WIFI_E_4WAY)return 0;
    /* One pass in priority order plus at most one compatible cold retry.
     * If the preferred AP is absent, try the other saved channels before
     * doing a long unrestricted search. An already linked network gets
     * the old DHCP recovery immediately. */
    if(!compat_used23&&(available23<=1||result!=WIFI_E_JOIN||W->link_up)){
        compat_used23=retry15=1;
        return 1;
    }
    if(next_slot23<available23){
        candidate23=next_slot23++;
        retry15=0;
        return 1;
    }
    if(!compat_used23){
        candidate23=0;
        compat_used23=retry15=1;
        return 1;
    }
    autoTry13=0;afterAuto13=1;return 2;
}
static const char*join_status15(void){
    if(stored13==-2)return "记录不可用，请到管理网络中忘记旧记录";
    if(stored13<0)return "未保存网络，请检查 SD 卡";
    if(stored13>0)return disabled13?"已记住，自动连接已关闭":"已记住网络";
    if(W->ip_addr&&autoTry13)return "已自动连接";
    if(W->ip_addr&&W->join_req&&!wantSave13)return "仅本次连接";
    return "";
}
int network_info13(char*ssid,int*off,int*z,char*stamp){
    network13_t n;
    read_prefs14();
    *off=disabled13;*z=zone13;
    int ok=profile13(&n);
    if(ok>0)_sanitize(ssid,n.ssid,32);
    crypto_wipe(&n,sizeof n);
    u32 last=last_sync13();
    if(last){
        rtc_time_t t;max77620_rtc_epoch_to_date(last,&t);
        s_printf(stamp,"上次校时    %04d-%02d-%02d   %02d:%02d UTC",t.year,t.month,t.day,t.hour,t.min);
    }else strcpy(stamp,"尚未保存校时结果，联网检查更新后会自动保存。");
    return ok;
}
int network_save13(int off,int z){FILINFO st;if(f_stat(CFG14,&st)==FR_NO_FILE&&f_stat(OLD_CFG14,&st)==FR_NO_FILE)return prefs_save13(off,z);return set_source14(4,NULL,off,z);}
int network_forget13(void){return forget13();}
int list_saved23(networks23_t *view){
    memset(view,0,sizeof *view);
    book23_t book;
    int n=read_book23(&book);
    if(n>0){
        memcpy(view->generation,generation23,sizeof generation23);
        for(int i=0;i<n;i++)_sanitize(view->names[i],book.row[i].ssid,32);
    }
    crypto_wipe(&book,sizeof book);
    return n;
}
static const char*clock_report13(void){
    if(clockFlags13&8)return "保存失败，请检查 SD 卡";
    if(clockFlags13&4)return "未同步 Nyx，请检查时区";
    if(clockFlags13&2)return "已与 Hekate 同步";
    if(clockFlags13&1)return "已保存校时结果";
    return NULL;
}

/* ---- the password keypad ---------------------------------------------
 *
 * LVGL's own keyboard (lv_kb) is compiled out here and its default map
 * wants the symbol font this GUI does not carry, so the keypad is a plain
 * button matrix over a one-line text area. "\202" and friends are the
 * matrix's width codes; LVGL hands the action the label without them. */
static const char *KB_LOWER[] = {
    "1","2","3","4","5","6","7","8","9","0","\n",
    "q","w","e","r","t","y","u","i","o","p","\n",
    "a","s","d","f","g","h","j","k","l","Del","\n",
    "ABC","z","x","c","v","b","n","m",".","-","\n",
    "#+=","\202空格","\202取消","\202仅本次","\203记住并连接","" };
static const char *KB_UPPER[] = {
    "1","2","3","4","5","6","7","8","9","0","\n",
    "Q","W","E","R","T","Y","U","I","O","P","\n",
    "A","S","D","F","G","H","J","K","L","Del","\n",
    "abc","Z","X","C","V","B","N","M","_","+","\n",
    "#+=","\202空格","\202取消","\202仅本次","\203记住并连接","" };
/* The corner key is the way back, where "#+=" is on the letter maps. */
static const char *KB_SYM[] = {
    "!","@","#","$","%","^","&","*","(",")","\n",
    "-","_","=","+","[","]","{","}",";",":","\n",
    "'","\"",",",".","<",">","/","?","~","`","\n",
    "ABC","\\","|","Del","\n",
    "abc","\202空格","\202取消","\202仅本次","\203记住并连接","" };

/* The card the keypad sits on: the screen's width less the margins, tall
 * enough for a title, the one line being typed and five key rows, and
 * centred so neither console bar is covered. */
#define PW_W       GUI_CONTENT_W
#define PW_H       520
#define PW_X       ((GUI_W - PW_W) / 2)
#define PW_Y       ((GUI_H - PW_H) / 2)
#define PW_PAD     24
#define PW_KB_Y    (PW_PAD + 118)

static void _run(void);     /* the scan, which the keypad also starts */

/* The list as it was when a card went up, put back when it closes:
 * deleting the card hands the focus to some other row, and the page
 * scrolls after it. A touched row never takes the focus (the card freezes
 * the group first), so the row is passed in rather than read back. */
static lv_obj_t  *s_view_obj;
static lv_coord_t s_view_y;

static void _view_keep(lv_obj_t *row)
{
    s_view_obj = row ? row : lv_group_get_focused(gui_group());
    s_view_y = lv_obj_get_y(lv_page_get_scrl(s_page));
}

/* New results are a new list, already at the top: nothing to go back to. */
static void _view_forget(void)
{
    s_view_obj = NULL;
    s_view_y = 0;
}

static void _view_back(void)
{
    lv_obj_t *o = s_view_obj ? s_view_obj : s_btn;
    lv_coord_t y = s_view_y;
    _view_forget();
    if (o)
        lv_group_focus_obj(o);
    /* Focusing starts a 150 ms scroll, which would undo this one. */
    lv_obj_t *scrl = lv_page_get_scrl(s_page);
    lv_anim_del(scrl, (lv_anim_fp_t)lv_obj_set_y);
    lv_obj_set_y(scrl, y);
}

static void _pw_close(void)
{
    if (!s_pw_bg)
        return;
    lv_group_focus_freeze(gui_group(), false);
    gui_keypad_grab(false);
    if(s_pw_ta)lv_ta_set_text(s_pw_ta,"");
    lv_obj_del(s_pw_bg);
    s_pw_bg = s_pw_ta = s_pw_kb = NULL;
    _view_back();
}

/* LVGL keeps the selection as an index into the map, and the symbol map
 * is six keys shorter: switched, the index can point past its end and no
 * direction moves it. So a switch selects the mode key that switches
 * back, in the same place on every map - the first of the fourth row
 * (after three rows of ten), or the corner, first of the last row of
 * four. */
#define KB_ROW4   30

static void _pw_select(lv_obj_t *kb, bool corner)
{
    lv_btnm_ext_t *ext = lv_obj_get_ext_attr(kb);
    if (ext->btn_id_pr == LV_BTNM_PR_NONE)
        return;                 /* nothing was selected: leave it that way */
    ext->btn_id_pr = corner ? (u16)(ext->btn_cnt - 5) : KB_ROW4;
    lv_obj_invalidate(kb);
}

static lv_res_t _pw_key(lv_obj_t *kb, const char *txt)
{
    if (!strcmp(txt, "取消")) {
        _pw_close();
        return LV_RES_INV;
    }
    if (!strcmp(txt, "记住并连接")||!strcmp(txt, "仅本次")) {
        const char *t = lv_ta_get_text(s_pw_ta);
        u32 n = strlen(t);
        if(!s_pick_ssid[0]||((n||secured13)&&n<8)||n>63){
            lv_label_set_text(keyInfo13,"请输入 8 至 63 位密码。");
            return LV_RES_OK;
        }
        if(!n&&!strcmp(txt,"记住并连接")){
            lv_label_set_text(keyInfo13,"开放网络请选「仅本次」。");
            return LV_RES_OK;
        }
        if(!strcmp(txt,"记住并连接")&&!room_for23(s_pick_ssid)){
            lv_label_set_text(keyInfo13,"已满 5 个网络，请选「仅本次」。");
            return LV_RES_OK;
        }
        autoTry13=0;wantSave13=!strcmp(txt,"记住并连接");
        memcpy(s_pick_psk, t, n);
        s_pick_psk[n] = 0;
        s_pick_ready = true;
        _pw_close();
        if (!s_running)
            _run();
        return LV_RES_INV;
    }
    if (!strcmp(txt, "Del")) {
        lv_ta_del_char(s_pw_ta);
        return LV_RES_OK;
    }
    if (!strcmp(txt, "空格")) {
        lv_ta_add_char(s_pw_ta, ' ');
        return LV_RES_OK;
    }
    if (!strcmp(txt, "abc")) {
        bool corner = s_pw_map == 2;    /* the symbol map's "abc" is there */
        s_pw_map = 0;
        lv_btnm_set_map(kb, KB_LOWER);
        _pw_select(kb, corner);
        return LV_RES_OK;
    }
    if (!strcmp(txt, "ABC")) {
        s_pw_map = 1;
        lv_btnm_set_map(kb, KB_UPPER);
        _pw_select(kb, false);
        return LV_RES_OK;
    }
    if (!strcmp(txt, "#+=")) {
        s_pw_map = 2;
        lv_btnm_set_map(kb, KB_SYM);
        _pw_select(kb, true);
        return LV_RES_OK;
    }
    for (const char *c = txt; *c; c++)
        lv_ta_add_char(s_pw_ta, (u32)(u8)*c);
    return LV_RES_OK;
}

/* The chosen network's name is kept as the bytes the chip reported, not
 * as the screen's folded form: it is what goes back to the firmware. */
static void _pw_open(lv_obj_t *row, u32 r)
{
    const wifi_bss_t *b = &s_bss[r];
    u32 n = b->ssid_len > 32 ? 32 : b->ssid_len;
    memcpy(s_pick_ssid, (const void *)b->ssid, n);
    s_pick_ssid[n] = 0;secured13=(b->flags&1)!=0;

    _view_keep(row);
    s_pw_bg = gui_dim();
    lv_obj_t *card = gui_panel(s_pw_bg, PW_X, PW_Y, PW_W, PW_H);

    char name[40], line[80];
    _sanitize(name, (const char *)b->ssid, b->ssid_len);
    s_printf(line, "%s    %s",secured13?"请输入密码":"开放网络",name[0]?name:"(hidden)");
    lv_obj_t *t = gui_label(card, &gui_font_30, GUI_COL_TEXT, line);
    lv_obj_set_pos(t, PW_PAD, PW_PAD);

    keyInfo13=gui_label(card,&gui_font_20,GUI_COL_HINT,"记住后，连接凭据将保存到 SD 卡。");
    lv_obj_align(keyInfo13,NULL,LV_ALIGN_IN_TOP_RIGHT,-PW_PAD,PW_PAD+5);
    lv_obj_set_width(t,PW_W-465);
    lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);
    lv_obj_set_size(t,PW_W-465,38);
    s_pw_ta = lv_ta_create(card, NULL);
    lv_ta_set_one_line(s_pw_ta, true);
    lv_ta_set_pwd_mode(s_pw_ta,true);
    lv_ta_set_text(s_pw_ta,"");
    lv_obj_set_width(s_pw_ta, PW_W - 2 * PW_PAD);
    lv_obj_set_pos(s_pw_ta, PW_PAD, PW_PAD + 50);

    s_pw_map = 0;
    s_pw_kb = lv_btnm_create(card, NULL);
    lv_btnm_set_map(s_pw_kb, KB_LOWER);
    lv_btnm_set_action(s_pw_kb, _pw_key);
    lv_obj_set_size(s_pw_kb, PW_W - 2 * PW_PAD, PW_H - PW_KB_Y - PW_PAD);
    lv_obj_set_pos(s_pw_kb, PW_PAD, PW_KB_Y);

    /* The matrix takes the directions itself (it walks its own keys), so
     * the row move in gui_main.c stands aside while it is open. */
    lv_group_add_obj(gui_group(), s_pw_kb);
    lv_group_focus_obj(s_pw_kb);
    lv_group_focus_freeze(gui_group(), true);
    gui_keypad_grab(true);


}

static lv_res_t _act_row(lv_obj_t *row)
{
    for (u32 r = 0; r < ROWS_MAX; r++)
        if (s_row[r] == row) {
            if (!s_running && !s_pw_bg)
                _pw_open(row, r);
            break;
        }
    return LV_RES_OK;
}

static void _show_results(void)
{
    u32 n = W->nbss < ROWS_MAX ? W->nbss : ROWS_MAX;
    u8 order[ROWS_MAX];
    for (u32 i = 0; i < n; i++)
        order[i] = i;
    for (u32 i = 1; i < n; i++)                    /* strongest first */
        for (u32 j = i; j > 0 && W->bss[order[j]].rssi > W->bss[order[j - 1]].rssi; j--) {
            u8 t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }

    char buf[160];
    for (u32 r = 0; r < ROWS_MAX; r++) {
        if (r >= n) {
            gui_hide(s_row[r], true);
            continue;
        }
        memcpy(&s_bss[r], (const void *)&W->bss[order[r]], sizeof(s_bss[r]));
        const wifi_bss_t *b = &s_bss[r];
        char ssid[34];
        _sanitize(ssid, (const char *)b->ssid, b->ssid_len);
        s_printf(buf, "%s%s", ssid[0] ? ssid : "#" GUI_HEX_HINT " (hidden)#",
                 (b->flags & 1) ? "  #" GUI_HEX_HINT " " ICON_SHIELD "#" : "");
        lv_label_set_text(s_row_name[r], buf);
        const char *col = b->rssi >= -60 ? GUI_HEX_OK
                        : b->rssi >= -75 ? GUI_HEX_WARN : GUI_HEX_FAIL;
        s_printf(buf, "#%s %d dBm#   channel %d (%s GHz)   %02X:%02X:%02X:%02X:%02X:%02X",
                 col, b->rssi, b->channel, (b->flags & 2) ? "5" : "2.4",
                 b->bssid[0], b->bssid[1], b->bssid[2],
                 b->bssid[3], b->bssid[4], b->bssid[5]);
        if(!expert11)s_printf(buf,"%s GHz     信号%s",(b->flags&2)?"5":"2.4",b->rssi>=-60?"强":b->rssi>=-75?"一般":"弱");
        lv_label_set_text(s_row_sub[r], buf);
        gui_hide(s_row[r], false);
        char raw[200];
        _escape(raw, (const char *)b->ssid, b->ssid_len);
        s_printf(buf, "gui: wifi: bss %d dBm ch %d %s\n", b->rssi, b->channel,
                 raw);
        gui_uart_puts(buf);
    }

    /* The scrollable ends at the last result, so scrolling does not run
     * on into the rows that are hidden. */
    lv_obj_set_height(lv_page_get_scrl(s_page), (n ? n : 1) * ROW_H);

    /* Back to the top: the focus may have scrolled it among hidden rows. */
    lv_obj_set_y(lv_page_get_scrl(s_page), 0);
    _view_forget();
}

/* The block grows a line when a handshake ran and two when the firmware
 * log is shown, so it hangs from the bottom of the content rather than
 * starting at a fixed line and running into the bar below. */
static void _info_set(const char *text)
{
    lv_label_set_text(s_info, text);
    lv_coord_t y = GUI_BOTTOM - lv_obj_get_height(s_info);
    lv_obj_set_y(s_info, y);
    /* And the list above gives way to it, in whole rows. */
    lv_coord_t h = y - 10 - LIST_Y;
    h -= h % ROW_H;
    if (h < ROW_H)
        h = ROW_H;
    lv_obj_set_height(s_page, h);
}

static void _show_info(void)
{
    char buf[512], keys[80];
    u32 cid = W->chipid;
    /* What the handshake saw, when one was asked for: a firmware that
     * keeps the AP's key frames to itself shows frames but no EAPOL. */
    keys[0] = 0;
    if (W->sw_sup)
        s_printf(keys, "; keys %d in, %d out, %d frames up, %d posted",
                 W->rx_eapol, W->tx_eapol, W->rx_frames, W->rx_posted);
    s_printf(buf,
        "Chip ID     %X rev %d (ChipCommon %08X)\n"
        "Firmware    %s\n"
        "MAC         %02X:%02X:%02X:%02X:%02X:%02X\n"
        "Booted in   %d ms, scan %d ms, %d events%s",
        cid & 0xFFFF, (cid >> 16) & 0xF, cid,
        W->fw_ver[0] ? (const char *)W->fw_ver : s_fw.fw_tail,
        W->mac[0], W->mac[1], W->mac[2], W->mac[3], W->mac[4], W->mac[5],
        W->fw_up_ms, W->scan_ms, W->events,
        W->link_up ? (W->keyed ? "\nLinked      associated and keyed"
                               : "\nLinked      associated (open)") : "");
    if (keys[0] && W->link_up)
        strcat(buf, keys);
    else if (keys[0])
        strcat(buf, "\nKey frames  none: the link never came up");
    _info_set(buf);
}

/* The firmware's own log, last lines, when something went wrong. */
static void _show_console(void)
{
    u32 len = W->console_len < WIFI_CONSOLE_MAX ? W->console_len : 0;
    if (!len)
        return;
    const char *c = (const char *)W->console;
    u32 start = len, lines = 0;
    while (start > 0 && lines < 5)      /* the lines wrap */
        if (c[--start] == '\n' && start + 1 < len)
            lines++;
    char buf[640];
    u32 o = 0;
    for (u32 i = start; i < len && o < sizeof(buf) - 1; i++)
        buf[o++] = (c[i] == '#') ? '?' : c[i];
    buf[o] = 0;
    _info_set(buf);
    gui_uart_puts("gui: wifi: firmware console tail follows\n");
    gui_uart_puts(buf);
    gui_uart_puts("\n");
}

/* ---- the connection card ---------------------------------------------
 *
 * A join's five stages under a bar, each pending, running, done, failed
 * or not needed on this network. The last two are the IP stack's - an
 * address, then an echo off the internet - which is what tells a chip
 * that associated from one that carries data. */

#define CX_W      GUI_CONTENT_W
#define CX_H      580
#define CX_X      ((GUI_W - CX_W) / 2)
#define CX_Y      ((GUI_H - CX_H) / 2)
#define CX_PAD    28
#define CX_ROW0   (CX_PAD + 150)
#define CX_ROW_H  56

/* Where each stage's detail column starts, so the five read as a table. */
#define CX_DET_X  (CX_PAD + 470)

enum { CX_PEND, CX_RUN, CX_DONE, CX_FAIL, CX_SKIP };

static const char *CX_NAME[CX_N] = {
    "开启无线网络",
    "连接网络",
    "验证密码",
    "获取网络地址",
    "同步时间",
    "下载并验证",
};

/* How far the run got, as a stage each. A stage is running when the one
 * before it is done and this one is not, which keeps the five in step
 * with the mailbox without a second state machine to go stale. */

// Exclusive file for this specific release. A checkpoint is never bootable.
extern unsigned nx_install,nx_installed,nx_required,component9;
extern const char *self_apply(const u8*,u32,u32,u32);
extern unsigned latest10(unsigned);
extern int cache10(const unsigned char*,unsigned);
extern const char *db_install9(const u8*,unsigned);
extern const char *hk_apply(const u8*,u32,u32,u32);
extern void component_page9(void);
extern void wifi_back11(void);
extern const char *nx_apply(const u8*,u32,u32,u32);
extern unsigned installed11(unsigned),revision9(void);
extern int refresh12(void),install_ok9(unsigned,unsigned,unsigned);
extern int nx_success12(void),hk_success12(void),self_success12(void);
extern void status7(const char*);
extern void self_version12(unsigned);

static const char *const files12[]={"Atmosphere","Hekate","NX Boot","兼容性数据"};
static const unsigned order12[]={1,0,2};
static unsigned ui12(unsigned slot){return slot==2?3:slot;}
static unsigned slot12(unsigned c){return c==3?2:c;}
static unsigned word12(const volatile u8*p){
    return p[0]|p[1]<<8|p[2]<<16|(unsigned)p[3]<<24;
}
static const volatile u8 *entry12(unsigned i){return W->catalog+16+296*i;}
static const char *const checkpoints12[]={"nxboot/stable7.part","nxboot/hekate9.part","nxboot/self10.part"};
typedef struct {unsigned size,owned,error,resets;} checkpoint12;
static checkpoint12 cp12[3];
static unsigned focus12(void){return component9==WIFI_BATCH?(W->active12<3?W->active12:0):(component9==2||component9==5)?0:slot12(component9);}
#define cp_size (cp12[focus12()].size)
#define cp_error (cp12[focus12()].error)
#define CP_BLOCK 262144u
static const char *saved;
static u8 *storage12(unsigned i){return WIFI_ZIP(component9==WIFI_BATCH?i:0);}

static void cp_load(unsigned i){
    checkpoint12 *cp=cp12+i;
    if(!g_sd_ok||sd_mount()){cp->error=1;return;}
    FIL file;UINT got=0;char tag[64];
    FRESULT r=f_open(&file,checkpoints12[i],FA_READ);
    if(r==FR_NO_FILE)return;
    if(r!=FR_OK){cp->error=1;return;}
    unsigned size=0;
    int ok=f_size(&file)>=64 && f_size(&file)<WIFI_ZIP_SLOT+64 &&
        f_read(&file,tag,64,&got)==FR_OK && got==64 && !memcmp(tag,"NXWIFI7",8);
    if(ok){
        size=f_size(&file)-64;
        ok=f_read(&file,storage12(i),size,&got)==FR_OK&&got==size;
    }
    if(f_close(&file)!=FR_OK||!ok){cp->error=1;return;}
    cp->owned=1;cp->size=size;
    if(component9==WIFI_BATCH){
        memcpy((void*)W->file12[i].previous,tag+8,32);
        W->file12[i].prefix=size;
    }else{
        memcpy((void*)W->previous,tag+8,32);
        W->count=W->committed=size;
    }
}
static void cp_clear(unsigned i){
    checkpoint12 *cp=cp12+i;
    if(cp->owned && f_unlink(checkpoints12[i])==FR_OK)cp->size=cp->owned=0;
}
static void cp_save(unsigned i,int final){
    int batch=component9==WIFI_BATCH;
    if(batch&&!(W->want12&(1u<<i)))return;
    checkpoint12 *cp=cp12+i;
    unsigned total=batch?word12(entry12(i)+4):W->total;
    unsigned resets=batch?W->file12[i].resets:W->resets;
    int invalid=batch?W->file12[i].invalid:W->invalid;
    if(cp->resets!=resets||invalid){
        cp->resets=resets;cp_clear(i);
        if(cp->owned)cp->error=1;
    }
    if(invalid||cp->error||!total||total>WIFI_ZIP_SLOT||W->release!=2)return;
    unsigned end=batch?W->file12[i].committed:W->committed;
    if(end>=total)end=total-1;
    if(!final)end=end/CP_BLOCK*CP_BLOCK;
    if(end<=cp->size)return;
    char tag[64]="NXWIFI7";
    memcpy(tag+8,(const void*)(batch?entry12(i)+8:W->digest),32);
    FIL file;UINT n=0;
    if(f_open(&file,checkpoints12[i],FA_WRITE|(cp->owned?FA_OPEN_EXISTING:FA_CREATE_NEW))!=FR_OK){
        cp->error=1;return;
    }
    int ok;
    if(!cp->owned)ok=f_write(&file,tag,64,&n)==FR_OK&&n==64;
    else ok=f_size(&file)==cp->size+64 && f_lseek(&file,cp->size+64)==FR_OK;
    if(ok)ok=f_write(&file,storage12(i)+cp->size,end-cp->size,&n)==FR_OK&&n==end-cp->size;
    if(f_close(&file)!=FR_OK||!ok){cp->error=1;return;}
    cp->size=end;cp->owned=1;
}
static void checkpoint_all12(int final){
    if(!W->join_req||component9==2||component9==5)return;
    if(component9==WIFI_BATCH){
        for(unsigned i=0;i<3;i++)cp_save(i,final);
    }else cp_save(slot12(component9),final);
}
static void init_files12(void){
    memset(cp12,0,sizeof cp12);
    if(component9==WIFI_BATCH){
        for(unsigned i=0;i<3;i++){
            W->file12[i].installed=installed11(ui12(i));
            if(W->file12[i].installed)cp_load(i);
        }
    }else if(component9!=2&&component9!=5)cp_load(slot12(component9));
}

static const char *store12(unsigned component,u8 *data,u32 total,u32 v,const u8 *expected){
    char path[80];
    s_printf(path,component==3?"nxboot/nxboot-%d.%d.%d.zip":component?"nxboot/hekate-%d.%d.%d.zip":"nxboot/ams-%d.%d.%d.zip",v>>24,(v>>16)&255,(v>>8)&255);
    char part[96];
    if(!total||total>8388608||W->release<2||W->release>3)return "Bad release";
    FIL f; UINT bw=0;
    u8 sha[32] __attribute__((aligned(16)));
    if(se_sha_hash_256_oneshot(sha,data,total) || memcmp(sha,expected,32))
        return "RAM hash failed";
    if(!g_sd_ok || sd_mount())return "SD mount failed";
    FILINFO info;
    FRESULT existing=f_stat(path,&info);
    if(existing==FR_OK&&info.fsize==total){
        if(f_open(&f,path,FA_READ)!=FR_OK)return "ZIP open failed";
        if(f_read(&f,data,total,&bw)!=FR_OK||bw!=total){f_close(&f);return "ZIP read failed";}
        if(f_close(&f)!=FR_OK||se_sha_hash_256_oneshot(sha,data,total)||memcmp(sha,expected,32))return "Move conflicting ZIP";
        goto verified;
    }
    if(existing!=FR_NO_FILE)return "ZIP conflict or SD error";
    /* Leave incomplete files alone after a power cut. Never truncate an
     * existing user file or let a stale temporary name block every retry. */
    unsigned seq=0;
    for(;;){
        s_printf(part,"%s.%d.tmp",path,seq);
        FRESULT r=f_open(&f,part,FA_WRITE|FA_CREATE_NEW);
        if(r==FR_OK)break;
        if(r!=FR_EXIST||++seq==32)return "TMP exists or SD error";
    }
    int err=f_write(&f,data,total,&bw);
    if(f_close(&f)!=FR_OK||err||bw!=total)return "SD write failed";
    if(f_open(&f,part,FA_READ)!=FR_OK)return "SD reopen failed";
    memset(data,0,total);
    err=f_read(&f,data,total,&bw);
    if(f_close(&f)!=FR_OK||err||bw!=total||se_sha_hash_256_oneshot(sha,data,total)||memcmp(sha,expected,32))
        return "SD readback failed";
    if(f_rename(part,path)!=FR_OK)return "SD rename failed";
verified:
    return NULL;
}
static const char *save_zip(void){
    if(setup_wifi23)return "已连接并验证更新信息。未安装更新。";
    if(component9==2)return db_install9((const u8*)W->catalog+904,W->count);
    if(W->count!=W->total)return "Incomplete download";
    u8 *data=WIFI_ZIP(0);
    const char *err=store12(component9,data,W->total,W->version,(const u8*)W->digest);
    if(err)return err;
    cp_clear(slot12(component9));
    if(!nx_install)return "已保存到 nxboot";
    const char *note=(component9==3?self_apply:component9?hk_apply:nx_apply)(data,W->total,W->version,nx_required);
    if(component9==3&&self_success12())self_version12(W->version);
    return note;
}
/* No writes to installed applications until every selected archive has
 * passed both RAM verification and an SD readback. Stage every component
 * before publishing one durable batch intent across the app journals. */
enum result12 {WAIT12, CURRENT12, CHANGED12, ABSENT12, UNSURE12, FAIL12, SKIP12};
static unsigned result12[4];
static const char *const labels12[]={"未安装更新","无需更新","已更新","未识别，已跳过","兼容性待确认","更新失败","已跳过"};
static int failed12;
#include "batch23.h"
static const char *problem12(unsigned i){
    failed12=1;result12[i]=FAIL12;
    return "更新准备失败，未安装软件。请检查 SD 卡。";
}
static const char *abort23(unsigned i){
    failed12=1;result12[i]=FAIL12;
    status7("安装失败，正在恢复整批更新。请勿拔卡。");
    return batch_recover23(0)==1?"更新失败，已恢复整批更新前的文件。请重启。":
                                  "需要恢复，请检查 SD 卡并重启。";
}
static const char *apply_batch23(int accepted){
    unsigned skipped=0,ready=0;
    const u8 *cat=(const u8*)W->catalog;
    if(!accepted||W->catlen<1080||W->catlen>sizeof W->catalog||
       W->want12>7||W->done12!=W->want12){
        failed12=1;
        return "更新信息验证失败，未安装软件。";
    }
    unsigned rev=word12(cat+908);
    if(!rev)return problem12(3);
    if(load_tx23(TX_ACTIVE23)!=0||!refresh12()){
        failed12=1;
        return "请检查 SD 卡并重启，未安装软件。";
    }
    int prior=load_tx23(TX_DONE23);
    memset(&tx23,0,sizeof tx23);
    tx23.magic=TX_MAGIC23;tx23.old_gui=installed11(3);
    if(rev>revision9()){
        tx23.new_size=W->catlen-968;
        if(tx23.new_size>sizeof tx23.next)return problem12(3);
        memcpy(tx23.next,cat+904,tx23.new_size);
        tx23.db_slot=db_preview23(tx23.next,tx23.new_size);
        if(!tx23.db_slot)return problem12(3);
        int n=read23(db_path23(),tx23.previous,sizeof tx23.previous);
        if(n<0||(n&&!db_signed23(tx23.previous,n)))return problem12(3);
        tx23.old_size=n;ready|=8;
        /* Re-identify every target using the proposed signed DB. */
        if(!refresh12()||revision9()!=rev)return problem12(3);
    }else result12[3]=CURRENT12;
    for(unsigned i=0;i<3;i++){
        unsigned version=word12(entry12(i)),size=word12(entry12(i)+4);
        unsigned local=installed11(ui12(i));
        if(local!=W->file12[i].installed || !version ||
           !!(W->want12&(1u<<i))!=(local&&version>local))return problem12(i);
        if(!local){result12[i]=ABSENT12;skipped++;continue;}
        if(version<=local){result12[i]=CURRENT12;continue;}
        if(i!=2&&!install_ok9(i,version,0)){
            result12[i]=UNSURE12;skipped++;continue;
        }
        if(!size||size>WIFI_ZIP_SLOT||W->file12[i].committed!=size)return problem12(i);
        ready|=1u<<i;
    }
    if(!ready)return skipped?"检查完成。已跳过未识别或兼容性待确认的项目。":"没有可用更新。";
    if(prior<0){
        failed12=1;
        return "整批备份记录异常，请先备份并检查 nxboot/restore23.dat。";
    }
    if((ready&4)&&legacy_gui14()){
        failed12=1;
        return "请从 nxboot 目录启动新版界面后再更新。";
    }
    tx23.mask=ready;
    status7("正在检查电量和 SD 卡空间。");
    const char *resource=resources23(ready);
    if(resource){failed12=1;return resource;}
    for(unsigned i=0;i<3;i++)if(ready&(1u<<i)){
        unsigned version=word12(entry12(i)),size=word12(entry12(i)+4);
        status7("正在验证下载文件，请勿拔卡。");
        if(store12(ui12(i),storage12(i),size,version,(const u8*)entry12(i)+8)){
            failed12=1;result12[i]=FAIL12;
            return "安装包校验或写入失败，请检查 nxboot 中的同名文件。";
        }
    }
    for(unsigned i=0;i<3;i++)if(ready&(1u<<i)){
        if(!op23[i](STAGE23,tx23.apps+i,storage12(i),word12(entry12(i)+4),word12(entry12(i))))
            return problem12(i);
    }
    if(!publish23())return problem12(3);
    for(unsigned k=0;k<3;k++){
        unsigned i=order12[k];
        if(!(ready&(1u<<i)))continue;
        char note[128];
        s_printf(note,"正在更新 %s，请勿断电。",files12[i]);status7(note);
        if(!op23[i](INSTALL23,tx23.apps+i,NULL,0,0))return abort23(i);
    }
    if(ready&8){
        status7("正在更新兼容性数据，请勿断电。");
        if(!db_swap23(1))return abort23(3);
    }
    if(!finish23())return abort23(3);
    for(unsigned i=0;i<4;i++)if(ready&(1u<<i)){
        if(i==2)self_version12(word12(entry12(i)));
        if(i<3)cp_clear(i);
        result12[i]=CHANGED12;
    }
    if(skipped)return "已更新可用项目，部分项目已跳过。请重启。";
    return (ready&7)?"更新完成，请重启。":"兼容性数据已更新，软件无需更新。";
}
static const char *save_batch12(int accepted){
    const char *result=apply_batch23(accepted);
    db_end23();
    return result;
}
static void batch_result12(void){
    for(unsigned i=0;i<CX_N;i++){
        char row[120];
        if(i<4){
            unsigned st=result12[i];
            const char *col=st==FAIL12?GUI_HEX_FAIL:st==CHANGED12?GUI_HEX_OK:GUI_HEX_HINT;
            const char *icon=st==FAIL12?ICON_FAIL:st==CURRENT12||st==CHANGED12?ICON_OK:ICON_INFO;
            s_printf(row,"#%s %s#  %s",col,icon,files12[i]);
            lv_label_set_text(s_cx_label[i],row);
            if(i<3&&st==CHANGED12){
                unsigned old=W->file12[i].installed,v=word12(entry12(i));
                s_printf(row,"#%s %s    %d.%d.%d  >  %d.%d.%d#",col,labels12[st],
                   old>>24,old>>16&255,old>>8&255,v>>24,v>>16&255,v>>8&255);
            }else s_printf(row,"#%s %s#",col,labels12[st]);
            lv_label_set_text(s_cx_detail[i],row);
        }else{
            lv_label_set_text(s_cx_label[i],"");lv_label_set_text(s_cx_detail[i],"");
        }
    }
    if(stored13||autoTry13){
        lv_label_set_text(s_cx_label[4],"Wi-Fi");
        lv_label_set_text(s_cx_detail[4],join_status15());
    }
    const char*ct=clock_report13();
    if(ct){
        lv_label_set_text(s_cx_label[5],"时间");
        lv_label_set_text(s_cx_detail[5],ct);
    }
    lv_bar_set_value(s_cx_bar,failed12?0:100);
    lv_label_set_text(s_cx_pct,failed12?"--":"100%");
    if(W->used_fallback&&strlen(saved)<185){
        char note[256];s_printf(note,"%s    /    已切换到 GitHub",saved);lv_label_set_text(s_cx_note,note);
    }else lv_label_set_text(s_cx_note,saved);
    int changed=!failed12&&(result12[0]==CHANGED12||result12[1]==CHANGED12||result12[2]==CHANGED12);
    lv_label_set_text(lv_obj_get_child(s_cx_done,NULL),changed?ICON_OK " 完成":ICON_LEFT " 返回");
    lv_obj_align(s_cx_done,NULL,LV_ALIGN_IN_BOTTOM_RIGHT,-CX_PAD,-CX_PAD);
}
static unsigned progress12(void){
    unsigned sum=0,received=0;
    for(unsigned i=0;i<3;i++)if(W->want12&(1u<<i)){
        unsigned total=word12(entry12(i)+4),have=W->file12[i].committed;
        if(total>WIFI_ZIP_SLOT||have>total)return 0;
        sum+=total;received+=have;
    }
    return sum?received*100u/sum:0;
}



static const char *cert_reason(u32 v){
    if(v==0xFFFFFFFFu || !v)return "Handshake failed";
    if(v&4)return "Name mismatch";
    if(v&8)return "Untrusted chain";
    if(v&0x200)return "Not yet valid";
    if(v&1)return "Expired";
    return "Verify failed";
}

static u32 _cx_reached(void)
{
    if (W->magic != WIFI_MBOX_MAGIC)
        return 0;
    u32 n = 0;
    if (W->step >= WIFI_ST_JOIN || W->link_up)
        n = 1;
    if (W->link_up)
        n = 2;
    if (!s_cx_psk || W->keyed)
        n = (n >= 2) ? 3 : n;
    if (W->net_step >= WIFI_NET_BOUND)
        n = 4;
    if(W->ntp_status>=2)n=5;
    if(W->net_step>=WIFI_NET_REACHED)n=6;
    return n;
}

static void _cx_detail(u32 i, char *out)
{
    out[0] = 0;
    switch (i) {
    case 0:
        if(W->radio_ms16)s_printf(out,"%d ms",W->radio_ms16);
        break;
    case 1:
        if (W->link_up)
            s_printf(out, "%02X:%02X:%02X:%02X:%02X:%02X, %d ms",
                     W->join_bssid[0], W->join_bssid[1], W->join_bssid[2],
                     W->join_bssid[3], W->join_bssid[4], W->join_bssid[5],
                     W->join_ms);
        break;
    case 2:
        if (!s_cx_psk)
            s_printf(out, "open network, none needed");
        else if (W->sw_sup)
            s_printf(out, "%d ms   /   RX %d   TX %d", W->auth_ms16,
                     W->rx_eapol, W->tx_eapol);
        else if(W->keyed)s_printf(out,"%d ms",W->auth_ms16);
        break;
    case 3:
        if (W->ip_addr)
            s_printf(out, "%d.%d.%d.%d, %d ms",
                     (W->ip_addr >> 24) & 0xFF, (W->ip_addr >> 16) & 0xFF,
                     (W->ip_addr >> 8) & 0xFF, W->ip_addr & 0xFF,
                     W->dhcp_ms);
        break;
    case 4: {
        static const char *const names[]={"","Aliyun","Tencent","Cloudflare","NTSC","Microsoft","Pool","Google"};
        const char *a=names[W->ntp_index<=7?W->ntp_index:0];
        const char *b=names[W->ntp_peer<=7?W->ntp_peer:0];
        rtc_time_t rt;
        max77620_rtc_epoch_to_date(W->epoch+W->elapsed/1000,&rt);
        if(W->ntp_status==1)s_printf(out,"Trying %s (%d/7)",a,W->ntp_index);
        if(W->ntp_status==2)s_printf(out,"%s+%s %04d-%02d-%02d %02d:%02d UTC",b,a,rt.year,rt.month,rt.day,rt.hour,rt.min);
        if(W->ntp_status==3)s_printf(out,"%d replies | %s %04d-%02d-%02d %02d:%02d",W->ntp_votes,clock_source,rt.year,rt.month,rt.day,rt.hour,rt.min);
        break;
    }
    case 5:
        if(W->phase){
            if(W->release==5)s_printf(out,"Release %d.%d.%d",W->version>>24,(W->version>>16)&255,(W->version>>8)&255);
            else if(W->wait_s) s_printf(out,"Retry %d/4 in %ds",W->retries,W->wait_s);
            else if(W->errline && W->phase==3) s_printf(out,"TLS %04X V%08X",W->tls_error,W->verify);
            else if(W->errline) s_printf(out,"P%d L%d TLS %04X TX%d Q%d", W->phase,W->errline,W->tls_error,W->txdone,W->txfull);
            else if(W->phase==5) s_printf(out,"%d / %d bytes",W->count,W->total);
            else s_printf(out,"%s   TX %d",W->phase==1?"DNS":W->phase==2?"TCP":W->phase==3?"TLS":W->phase==4?"HTTP":"SHA256",W->txdone);
        } else if (W->ping_sent)
            s_printf(out, "%d.%d.%d.%d: %d of %d, %d ms",
                     (W->ping_target >> 24) & 0xFF,
                     (W->ping_target >> 16) & 0xFF,
                     (W->ping_target >> 8) & 0xFF, W->ping_target & 0xFF,
                     W->ping_recv, W->ping_sent, W->ping_ms);
        break;
    default:
        break;
    }
}

static void _cx_update(void)
{
    if (!s_cx_up)
        return;
    if(component9==WIFI_BATCH&&saved){batch_result12();return;}
    u32 reached = _cx_reached();
    if (s_running)
        s_cx_ran = true;
    /* The card goes up before CPU0 is released, so "not running" only
     * means finished once it has been running. */
    bool over = (W->done == WIFI_MBOX_DONE) || (s_cx_ran && !s_running);

    for (u32 i = 0; i < CX_N; i++) {
        u32 st;
        if(i==5&&W->release==5)st=CX_SKIP;
        else if ((i == 2 && !s_cx_psk)||(i==4&&W->ntp_status==3))
            st = CX_SKIP;
        else if (i < reached)
            st = CX_DONE;
        else if (i == reached)
            st = over ? CX_FAIL : CX_RUN;
        else
            st = CX_PEND;

        const char *icon, *hex;
        switch (st) {
        case CX_DONE: icon = ICON_OK;      hex = GUI_HEX_OK;     break;
        case CX_FAIL: icon = ICON_FAIL;    hex = GUI_HEX_FAIL;   break;
        case CX_RUN:  icon = ICON_RIGHT;   hex = GUI_HEX_ACCENT; break;
        case CX_SKIP: icon = ICON_INFO;    hex = GUI_HEX_HINT;   break;
        default:      icon = ICON_UNKNOWN; hex = GUI_HEX_HINT;  break;
        }
        char buf[96];
        s_printf(buf, "#%s %s#  #%s %s#", hex, icon,
                 st == CX_PEND ? GUI_HEX_HINT : GUI_HEX_TEXT, CX_NAME[i]);
        lv_label_set_text(s_cx_label[i], buf);

        char det[96], out[128];
        _cx_detail(i, det);
        s_printf(out, "#%s %s#", st == CX_FAIL ? GUI_HEX_FAIL : GUI_HEX_HINT,
                 det);
        if(i==3&&W->ip_addr&&*join_status15()&&(!expert11||stored13<0)){
            s_printf(out,"#%s %s#",stored13<0?GUI_HEX_FAIL:GUI_HEX_HINT,join_status15());
            lv_label_set_text(s_cx_detail[i],out);
        }else lv_label_set_text(s_cx_detail[i],det[0]&&expert11?out:"");
    }


    char buf[180];
    u32 total=W->total, bytes=W->count;
    u32 progress=total && total<=8388608 && bytes<=total ? bytes*100u/total : 0;
    if(component9==WIFI_BATCH)progress=progress12();
    lv_bar_set_value(s_cx_bar,progress);
    if(reached<5||!total)strcpy(buf,"--");
    else s_printf(buf,"%d%%",progress);
    lv_label_set_text(s_cx_pct, buf);

    if(!over && reached>=5){
        const char *status=W->release==1?(component9==2?"检查版本":"检查更新"):cp_error?"RAM only":W->restart?"HTTP 200: full stream":W->resumed?"HTTP 206: resumed":"正在下载";
        s_printf(buf,"GitHub    %d KiB/s    %s",W->speed,status);
        if(component9==WIFI_BATCH){
            if(!W->want12)strcpy(buf,"正在检查更新...");
            else {
                unsigned i=focus12(),ver=word12(entry12(i)),kb=0,done=0;
                for(unsigned j=0;j<3;j++)if(W->want12&(1u<<j)){
                    kb+=word12(entry12(j)+4)/1024;done+=W->file12[j].committed/1024;
                }
                unsigned speed=W->speed;
                s_printf(buf,"%s %d.%d.%d    %d / %d KiB    %d KiB/s",files12[i],
                    ver>>24,(ver>>16)&255,(ver>>8)&255,done,kb,speed);
                if(speed&&done<kb){
                    char eta[48];s_printf(eta,"    约剩 %d 秒",1+(kb-done-1)/speed);strcat(buf,eta);
                }
            }
        }
        if(W->retries){char retry[48];s_printf(retry,"    重试 %d/%d",W->retries,W->retry_count);strcat(buf,retry);}
        lv_label_set_text(s_cx_note,buf);
    }
    if (over) {
        if(component9==5)s_printf(buf,"%s",saved?saved:"无法验证自定义源，请检查地址、令牌与网络。");
        else if(component9==2)s_printf(buf,"%s",saved?saved:"联网检查失败，已保留之前的规则。");
        else if(W->release==4)s_printf(buf,"获取更新失败。 HTTP %d TLS %04X",W->http,W->tls_error);
        else if(W->release==5)s_printf(buf,"已是最新版本。");
        else if(W->invalid)s_printf(buf,"Data mismatch. Reconnect for a clean download.");
        else if(W->errline && W->phase==3){
            rtc_time_t rt;
            max77620_rtc_epoch_to_date(W->epoch+W->elapsed/1000,&rt);
            s_printf(buf,"%s: %s   %s %04d-%02d-%02d %02d:%02d",
                W->site==3?"Custom":W->site==2?"Assets":"GitHub",cert_reason(W->verify),W->ntp_status==2?"NTP":clock_source,
                rt.year,rt.month,rt.day,rt.hour,rt.min);
        }else if(W->errline) s_printf(buf,"P%d L%d HTTP %d | Retry %d/%d | SD %d KiB",W->phase,W->errline,W->http,W->retries,W->retry_count,cp_size/1024);
        else if (reached == CX_N)
            s_printf(buf, "%s %d.%d.%d   |   %s",component9==3?"NX":component9?"HK":"AMS",W->version>>24,(W->version>>16)&255,(W->version>>8)&255,saved?saved:"Saving...");
        else if (W->link_up && W->net_why[0])
            s_printf(buf, "#" GUI_HEX_FAIL " %s#", (const char *)W->net_why);
        else if (W->why[0])
            s_printf(buf, "#" GUI_HEX_FAIL " %s#", (const char *)W->why);
        else
            s_printf(buf, "#" GUI_HEX_FAIL " Stopped at %s.#",
                     _step_name(W->step));
        if(component9!=5&&!expert11&&!saved&&W->net_step!=WIFI_NET_REACHED&&W->release!=5){
          if(W->release==4)strcpy(buf,"未能获取有效的更新信息，请稍后重试。");
          else if(W->invalid)strcpy(buf,"下载文件未通过校验。未安装软件，请重试。");
          else if(W->result==WIFI_E_JOIN)strcpy(buf,"未能连接，请检查 Wi-Fi 信号或选择其他网络。");
          else if(W->result==WIFI_E_PSK||W->result==WIFI_E_4WAY)strcpy(buf,"验证失败，请检查 Wi-Fi 密码或重试。");
          else if(reached<3)strcpy(buf,"无线网络启动失败，请重试。");
          else if(!W->ip_addr)strcpy(buf,"未获取到网络地址，请检查路由器后重试。");
          else strcpy(buf,"连接中断，请检查网络后重试。");
        }
        if(W->result==WIFI_E_JOIN&&W->ip_addr)strcpy(buf,"Wi-Fi 已断开，请重新连接后重试。");
        lv_label_set_text(s_cx_note, buf);
        lv_label_set_text(lv_obj_get_child(s_cx_done,NULL),ICON_LEFT " 返回");
        lv_obj_align(s_cx_done,NULL,LV_ALIGN_IN_BOTTOM_RIGHT,-CX_PAD,-CX_PAD);
    }
}

static void _cx_close(void)
{
    if (!s_cx_up)
        return;
    s_cx_up = false;
    lv_group_focus_freeze(gui_group(), false);
    lv_obj_del(s_cx_bg);
    s_cx_bg = NULL;
    s_cx_done = NULL;
    if(!s_running)gui_hide(s_btn,false);
    _view_back();
}

static lv_res_t _act_off(lv_obj_t *btn);
static lv_res_t restart_choice23(lv_obj_t*b,const char*text){
    int restart=!strcmp(text,"重启");gui_mbox_close(b);
    if(restart){
        if(s_chip_up){wifi_chip_stop();s_chip_up=false;}
        sd_end();do_reboot();
    }else gui_back();
    return LV_RES_INV;
}
static lv_res_t _cx_act_done(lv_obj_t *btn)
{
    if(s_running){
        lv_label_set_text(s_cx_note,"正在停止并保存进度...");
        gui_refresh_now();
        _act_off(btn);
    }else if(component9==WIFI_BATCH&&saved&&!failed12&&
             (result12[0]==CHANGED12||result12[1]==CHANGED12||result12[2]==CHANGED12)){
        static const char *opts[]={"\221返回","\221重启",""};
        lv_group_focus_freeze(gui_group(),false);
        gui_mbox("更新完成，现在重启主机吗？\n重启后可能需要重新载入启动器。",opts,restart_choice23);
    }else if(!expert11 && (saved||W->release==5)){gui_back();}else _cx_close();
    return LV_RES_INV;
}

static void _cx_open(const char *ssid, bool psk)
{
    s_cx_psk = psk;
    _view_keep(NULL);
    s_cx_bg = gui_dim();
    /* Leave the header hit targets above the modal shield. */
    lv_obj_set_pos(s_cx_bg,0,GUI_BAR_H);
    lv_obj_set_size(s_cx_bg,GUI_W,GUI_H-GUI_BAR_H);
    s_cx_card = gui_panel(s_cx_bg, CX_X, CX_Y-GUI_BAR_H, CX_W, CX_H);

    char line[80];
    s_printf(line, "%s | %s",expert11?s_fw.source:W->source_url[0]?"自定义源":"GitHub",ssid && ssid[0] ? ssid : "(hidden)");
    lv_obj_t *t = gui_label(s_cx_card, &gui_font_30, GUI_COL_TEXT, line);
    lv_obj_set_pos(t, CX_PAD, CX_PAD);

    s_cx_bar = lv_bar_create(s_cx_card, NULL);
    lv_obj_set_size(s_cx_bar, CX_W - 2 * CX_PAD - 120, 30);
    lv_obj_set_pos(s_cx_bar, CX_PAD, CX_PAD + 54);
    lv_bar_set_range(s_cx_bar, 0, 100);
    lv_bar_set_value(s_cx_bar, 0);

    s_cx_pct = gui_label(s_cx_card, &gui_font_30, GUI_COL_ACCENT, "0%");
    lv_obj_align(s_cx_pct, s_cx_bar, LV_ALIGN_OUT_RIGHT_MID, 24, 0);

    s_cx_note = gui_hint(s_cx_card, CX_W - 2 * CX_PAD,
                         "正在连接，请稍候。");
    lv_obj_set_pos(s_cx_note, CX_PAD, CX_PAD + 100);

    for (u32 i = 0; i < CX_N; i++) {
        s_cx_label[i] = gui_label(s_cx_card, &gui_font_30, GUI_COL_TEXT, "");
        lv_obj_set_pos(s_cx_label[i], CX_PAD, CX_ROW0 + (lv_coord_t)i * CX_ROW_H);
        s_cx_detail[i] = gui_label(s_cx_card, &gui_font_20, GUI_COL_HINT, "");
        lv_obj_set_pos(s_cx_detail[i], CX_DET_X,
                       CX_ROW0 + (lv_coord_t)i * CX_ROW_H + 5);
    }

    s_cx_done = gui_button(s_cx_card, ICON_CLOSE " 停止", _cx_act_done);
    lv_obj_align(s_cx_done, NULL, LV_ALIGN_IN_BOTTOM_RIGHT, -CX_PAD, -CX_PAD);
    lv_group_focus_obj(s_cx_done);

    lv_group_focus_freeze(gui_group(), true);
    s_cx_up = true;
    s_cx_ran = false;
    _cx_update();
}

/* ---- stopping ------------------------------------------------------- */

/* Radio Off is in the header only while there is a radio to turn off. */
static void _off_sync(void)
{
    if (s_off)
        gui_hide(s_off, !s_chip_up);
}

static void _stop(void)
{
    if (s_running) {
        wifi_cpu0_stop();
        bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
        snapshot16(&last_wifi16,W,start_us16,autoTry13&&retry15);
        if(autoTry13&&W->join_req&&W->magic==WIFI_MBOX_MAGIC&&next_slot23>1){
            last_wifi16.switches=next_slot23-1;
            last_wifi16.retried=compat_used23;
        }
        save_join15();
        if(W->net_step!=WIFI_NET_REACHED)checkpoint_all12(1);
        s_running = false;
    }
    if (s_clock_slow) {
        gui_clock_fast(true);
        s_clock_slow = false;
    }
    if (s_task) {
        lv_task_del(s_task);
        s_task = NULL;
    }
    remember_after_join13();
    gui_hide(s_btn,s_cx_up);
}

static void _abort_card(const char*reason)
{
    _stop();
    if(!s_cx_up)return;
    s_cx_ran=true;
    _cx_update();
    lv_label_set_text(s_cx_note,reason);
}

/* A load fault is before network authentication. Never send it through
 * saved-network retries, download completion or the installation path. */
static void radio_failure23(unsigned code,unsigned step,unsigned rc){
    _stop();
    _cx_close();
    if(s_chip_up){wifi_chip_stop();s_chip_up=false;}
    clear_input13();
    autoTry13=afterAuto13=0;
    load_error23(code,step,rc);
}

static void restart_radio17(void){
    _cx_close();
    if(s_chip_up){wifi_chip_stop();s_chip_up=false;_off_sync();}
    _run();
}

static lv_res_t choose_after17(lv_obj_t*btn,const char*text){
    int again=!strcmp(text,"重试"),pick=!strcmp(text,"选择网络");
    gui_mbox_close(btn);
    if(!again&&!pick){gui_back();return LV_RES_INV;}
    begin_saved23();retry15=0;autoTry13=again;afterAuto13=pick;
    restart_radio17();
    return LV_RES_INV;
}

static void explain_join17(void){
    static const char*buttons[]={"\221重试","\221选择网络","\221返回",""};
    const char*why;
    switch(last_wifi16.issue){
    case JOIN_OFFER17: why="未收到路由器分配的地址。";break;
    case JOIN_ACK17: why="未收到路由器的地址确认。";break;
    case JOIN_TX17: why="无法发送网络请求。";break;
    case JOIN_AUTH17: why="网络认证失败，请检查密码。";break;
    case JOIN_DOWN17: why="获取地址前连接已断开。";break;
    default: why="未能连接，请检查 Wi-Fi 信号。";break;
    }
    char note[180];
    s_printf(note,"自动连接失败\n%s\n已保留原网络设置。",why);
    _cx_update();
    lv_group_focus_freeze(gui_group(),false);
    gui_mbox(note,buttons,choose_after17);
}

static void _finish(void)
{
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY, false);
    unsigned issue=wifi_load_issue23(W->step,W->result);
    if(issue){radio_failure23(issue,W->step,W->result);return;}
    wifi_issue23=(wifi_issue23_t){0};
    char line[200];
    if (W->result == WIFI_OK) {
        if (W->join_req) {
            lv_label_set_text(s_title, W->link_up
                ? "#" GUI_HEX_OK " " ICON_WIFI "#  已连接"
                : "#" GUI_HEX_FAIL " " ICON_WIFI "#  未连接");
        } else {
            s_printf(line, "%s | %d networks", s_fw.source,W->nbss);
            _log(GUI_HEX_OK, ICON_OK, line);
            lv_label_set_text(s_title,
                line);
            _show_results();
        }
        if(expert11)_show_info();
        else if(!W->join_req){
          s_printf(line,"找到 %d 个网络",W->nbss);
          lv_label_set_text(s_title,line);
          lv_label_set_text(s_log,afterAuto13?
          "自动连接失败，请选择网络重新连接。\n\n选择「记住并连接」将移到首位。":
          "选择网络并输入密码。\n\n连接后自动检查并安装可用更新。\n\n请保持供电，不要拔卡。");
        }
        if (W->why[0])
            _log(GUI_HEX_WARN, ICON_WARN, (const char *)W->why);
    } else {
        s_printf(line, "stopped: %s", _step_name(W->step));
        _log(GUI_HEX_FAIL, ICON_FAIL, line);
        _log(GUI_HEX_FAIL, ICON_FAIL, (const char *)W->why);
        lv_label_set_text(s_title, "#" GUI_HEX_FAIL " " ICON_WIFI "#  搜索失败");
        /* A handshake that stopped: what the rings carried, for whoever is
         * debugging it. The console only - the step column is too narrow. */
        if (W->sw_sup) {
            s_printf(line, "gui: wifi: keys %d in, %d out, %d frames up, "
                     "%d posted; d2h ctrl %d/%d tx %d/%d rx %d/%d\n",
                     W->rx_eapol, W->tx_eapol, W->rx_frames, W->rx_posted,
                     W->ring_idx[0], W->ring_idx[1], W->ring_idx[2],
                     W->ring_idx[3], W->ring_idx[4], W->ring_idx[5]);
            gui_uart_puts(line);
            s_printf(line, "gui: wifi: join rc wsec %d auth %d sup %d pmk %d "
                     "sup0 %d; h2d ctrl %d/%d rxpost %d/%d max %d\n",
                     W->join_rc[0], W->join_rc[1], W->join_rc[2],
                     W->join_rc[3], W->join_rc[4], W->ring_idx[6],
                     W->ring_idx[7], W->ring_idx[8], W->ring_idx[9],
                     W->max_rxbufpost);
            gui_uart_puts(line);
        }
        _show_console();
        if (W->step >= WIFI_ST_CHIPID && W->chipid) {
            s_printf(line, "chip ID read %08X", W->chipid);
            _log(GUI_HEX_HINT, ICON_INFO, line);
        }
    }
    _stop();
    memset((void*)W->join_psk,0,sizeof W->join_psk);
    memset(s_pick_psk,0,sizeof s_pick_psk);
    int action17=retry_auto15();
    if(action17==1){restart_radio17();return;}
    if(action17==2){explain_join17();return;}
    if(!W->join_req&&unreadable15&&W->result==WIFI_OK){
        lv_label_set_text(s_log,"旧网络记录不可用。\n\n在「网络与时间」的「管理网络」中查看。\n\n也可选择仅本次连接。");
    }
    if(!W->join_req&&missing13&&s_fw_ok){
        if(expert11)_log(GUI_HEX_HINT,ICON_INFO,"已使用无线固件缓存，无需 prod.keys。");
        else _info_set("已使用无线固件缓存，无需 prod.keys。");
    }
    int accepted10=component9!=5&&W->join_req&&W->catlen&&g_sd_ok&&!sd_mount()&&cache10((const u8*)W->catalog,W->catlen);
    clockFlags13=component9==5?0:save_time13(accepted10,zone13);
    if(accepted10)foreground_notice23();
    if(W->done==WIFI_MBOX_DONE && W->result==WIFI_OK && W->join_req && W->net_step==WIFI_NET_REACHED)
    {
        /* No cancellation during the synchronous FatFs commit/rollback. */
        lv_obj_set_hidden(s_cx_done,true);
        gui_win_close_hide(true);
        gui_hide(s_off,true);
        lv_label_set_text(s_cx_note,"正在验证文件，请勿断电。");
        gui_refresh_now();
        saved=component9==5?"连接成功，清单签名已验证。":component9==WIFI_BATCH?save_batch12(accepted10):accepted10?save_zip():"Catalog cache failed. No installation.";
        gui_win_close_hide(false);
        _off_sync();
        lv_obj_set_hidden(s_cx_done,false);
        lv_group_focus_freeze(gui_group(),false);
        lv_group_focus_obj(s_cx_done);
        lv_group_focus_freeze(gui_group(),true);
        if(nx_install){
            nx_install=0;
            lv_label_set_text(s_log,"操作已结束。请返回查看版本。");
        }
    }
    _cx_update();
    if(component9==WIFI_BATCH&&saved){
        gui_refresh_now();
        batch_elapsed23=get_tmr_ms()-batch_start23;
    }
}

static void _tick(void *param)
{
    (void)param;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY, false);
    volatile cpu_mbox_t *mb = (volatile cpu_mbox_t *)CPU_MBOX_ADDR;
    u32 now = get_tmr_ms();

    if (W->heartbeat != s_hb || mb->heartbeat != s_stub_hb) {
        s_hb = W->heartbeat;
        s_stub_hb = mb->heartbeat;
        s_last_move = now;
    }
    if (W->magic == WIFI_MBOX_MAGIC && W->step != s_last_step) {
        s_last_step = W->step;
        if(!expert11 && !W->join_req && s_last_step<WIFI_ST_JOIN)
            lv_label_set_text(s_log,wifi_step23(s_last_step));
        if (s_last_step > WIFI_ST_ENUM)
            _log(GUI_HEX_HINT, ICON_INFO, _step_name(s_last_step));
    }
    save_join15();
    if(W->done!=WIFI_MBOX_DONE)checkpoint_all12(0);
    _cx_update();
    if (W->done == WIFI_MBOX_DONE) {
        _finish();
        return;
    }

    char line[160];
    if (mb->exc_taken == CPU_MBOX_EXC) {
        if(W->magic!=WIFI_MBOX_MAGIC||W->step<WIFI_ST_JOIN){
            radio_failure23(WD_FAULT,W->magic==WIFI_MBOX_MAGIC?W->step:0,0);
            return;
        }
        /* Two lines: the name and the registers do not fit the column
         * side by side. The step name is only meaningful once the image
         * has claimed the mailbox. */
        s_printf(line, "CPU0 fault at %s",
                 W->magic == WIFI_MBOX_MAGIC ? _step_name(W->step) : "bring-up");
        _log(GUI_HEX_FAIL, ICON_FAIL, line);
        s_printf(line, "ESR %08X FAR %08X", mb->exc_esr, mb->exc_far);
        _log(GUI_HEX_FAIL, ICON_FAIL, line);
        lv_label_set_text(s_title, "#" GUI_HEX_FAIL " " ICON_WIFI "#  搜索失败");
        _abort_card("CPU0 fault. Back to retry.");
        return;
    }
    if (now - s_last_move > WIFI_STALL_MS || now - s_t0 > (component9==WIFI_BATCH?2460000u:WIFI_CEILING_MS)) {
        if(W->magic!=WIFI_MBOX_MAGIC||W->step<WIFI_ST_JOIN){
            radio_failure23(WD_TIMEOUT,W->magic==WIFI_MBOX_MAGIC?W->step:0,0);
            return;
        }
        if (W->magic == WIFI_MBOX_MAGIC)
            s_printf(line, "stalled: %s", _step_name(W->step));
        else
            s_printf(line, "bring-up stalled, stage %d",
                     mb->stage);
        _log(GUI_HEX_FAIL, ICON_FAIL, line);
        lv_label_set_text(s_title, "#" GUI_HEX_FAIL " " ICON_WIFI "#  搜索失败");
        _abort_card("Wi-Fi timeout. Back to retry.");
    }
}

/* ---- starting ------------------------------------------------------- */

#ifdef HAVE_CPU_WIFI
static int stage_radio23(unsigned component,const char **failure){
    stage_error23=0;
    *failure=!s_fw.fw?"firmware buffer missing":!s_fw.fw_len?"firmware empty":
        s_fw.fw_len>WIFI_FW_MAX?"firmware exceeds staging limit":NULL;
    if(*failure){stage_error23=WD_SIZE;return 0;}
    if(!s_fw.nvram||!s_fw.nvram_len){
        *failure=!s_fw.nvram?"NVRAM buffer missing":"NVRAM empty";
        stage_error23=WD_CONFIG;return 0;
    }
    if(cpu_wifi_bin_size>WIFI_IMG_MAX){
        *failure="driver image exceeds staging limit";stage_error23=WD_IMAGE;return 0;
    }
    u32 nvlen=wlanfw_nvram_detail(s_fw.nvram,s_fw.nvram_len,
                                  (u8 *)WIFI_NVRAM_ADDR,WIFI_NVRAM_MAX,failure);
    if(!nvlen){stage_error23=WD_CONFIG;return 0;}
    memcpy((void *)WIFI_FW_ADDR, s_fw.fw, s_fw.fw_len);
    W->component=component;W->floor10=latest10(4);
    W->fw_len = s_fw.fw_len;
    W->nvram_len = nvlen;
    W->scan_time_ms = WIFI_SCAN_MS;
    return 1;
}
static int seed_radio23(void){
    u8 seed[80] __attribute__((aligned(64)))={0};
    int ok=!se_rng_pseudo(seed,80)&&memcmp(seed,seed+16,16);
    if(ok){memcpy((void*)W->seed,seed,48);memcpy((void*)W->nonce,seed+48,32);}
    crypto_wipe(seed,sizeof seed);
    return ok;
}
#endif
#include "notice23.h"

static void _run(void)
{
    if(!autoTry13||(!retry15&&!candidate23))start_us16=get_tmr_us();
    static char why[LOADER_CAP23];
    why[0]=0;
    _cx_close();stored13=clockFlags13=hint_saved16=0;
    /* Clear stale results before any early return that may call _stop. */
    memset((void *)W,0,sizeof(wifi_mbox_t));
    if(!preflight13()){clear_input13();gui_hide(s_btn,false);return;}
    s_logbuf[0] = 0;
    int joining16=(autoTry13&&!disabled13)||s_pick_ready;
    lv_label_set_text(s_log,expert11?"":joining16?"正在连接 Wi-Fi，请稍候。":"正在搜索附近的无线网络，请稍候。");
    _info_set("");
    lv_label_set_text(s_title,joining16?"#" GUI_HEX_ACCENT " " ICON_WIFI "#  正在连接...":
        "#" GUI_HEX_ACCENT " " ICON_WIFI "#  正在搜索...");
    gui_hide(s_btn, true);
    gui_refresh_now();

#ifndef HAVE_CPU_WIFI
    clear_input13();load_error23(WD_IMAGE,0,0);
    return;
#else
    if (!s_fw_ok) {
        lv_label_set_text(s_log,"正在准备无线文件...");
        gui_refresh_now();
        gui_input_hold(true);
        int r = wlanfw_extract(&s_fw, why, sizeof(why), _extract_step);
        if(!r)crypto_wipe(why,sizeof why);
        gui_input_hold(false);
        if (r) {
            unsigned code=cache_error23?WD_IO:cache_present23?WD_CACHE:WD_RESOURCE;
            record_failure23(code,0,0,r,why,sizeof why);
            clear_input13();
            return;
        }
        s_fw_ok = true;
        lv_label_set_text(s_log,"正在准备无线驱动...");
    }
    char line[160];
    s_printf(line, "%s, %d bytes", s_fw.source, s_fw.fw_len);
    _log(GUI_HEX_OK, ICON_OK, line);

    /* Stage the inputs, the NVRAM in the chip's binary form. */
    const char *failure=NULL;
    if(!stage_radio23(component9,&failure)){
        strcpy(why,failure?failure:"radio staging failed");
        clear_input13();record_failure23(stage_error23,0,0,-1,why,sizeof why);return;
    }
    W->install=nx_install;W->installed=nx_installed;
    /* Select this automatic candidate, an explicit manual join, or a scan. */
    if(autoTry13&&!disabled13){
        network13_t net;
        if(selected_saved23(&net)){
            W->join_req=1;W->use_saved13=1;
            memcpy((void*)W->join_ssid,net.ssid,33);
            memcpy((void*)W->saved_psk13,net.psk,32);
            W->compat_join17=!!retry15;
            if(!W->compat_join17)load_hint16(&net);
        }else{autoTry13=0;unreadable15=1;}
        crypto_wipe(&net,sizeof net);
    }else if (s_pick_ready) {
        W->join_req = 1;
        memcpy((void *)W->join_ssid, s_pick_ssid, sizeof(W->join_ssid));
        memcpy((void *)W->join_psk, s_pick_psk, sizeof(W->join_psk));
    } else {
        W->join_req=0;
    }
    saved=NULL;failed12=0;memset(result12,0,sizeof result12);
    if(W->join_req){
        if(!transfer14(component9==5)){
            clear_input13();autoTry13=0;lv_label_set_text(s_log,"请检查 SD:/nxboot/config.ini 后重试。");gui_hide(s_btn,false);return;
        }
        rtc_time_t rtc;get_tls_time(&rtc);
        s_printf(line,"%s %04d-%02d-%02d",clock_source,rtc.year,rtc.month,rtc.day);
        _log(GUI_HEX_HINT,ICON_INFO,line);
        if(!seed_radio23()){
            clear_input13();_log(GUI_HEX_FAIL,ICON_FAIL,"SE RNG unavailable");gui_hide(s_btn,false);return;
        }
        init_files12();

        if(cp_error)_log(GUI_HEX_WARN,ICON_WARN,"Checkpoint unavailable");
        if(cp_size){
            s_printf(line,"Resume: %d bytes",cp_size);
            _log(GUI_HEX_OK,ICON_OK,line);
        }
    }
    W->in_magic = WIFI_MBOX_MAGIC;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY, false);

    /* A join gets the card over the list; a scan redraws the list. */
    if (W->join_req) {
        lv_label_set_text(s_title,
            "#" GUI_HEX_ACCENT " " ICON_WIFI "#  正在连接...");
        char safe[40];_sanitize(safe,(const char*)W->join_ssid,32);
        _cx_open(safe,W->use_saved13||W->join_psk[0]!=0);
        if(autoTry13)lv_label_set_text(s_cx_note,retry15?"正在使用兼容模式重试，请稍候。":
            candidate23?"正在尝试下一个已保存的网络。":"正在连接已记住的 Wi-Fi...");
    } else {
        for (u32 r = 0; r < ROWS_MAX; r++)
            gui_hide(s_row[r], true);
    }

    _log(GUI_HEX_HINT, ICON_INFO, "PCIe bring-up and CPU0 start");
    gui_refresh_now();
    /* The payload's clocks, as for the health check: the bring-up derives
     * the UPHY management clock from PLLP. */
    gui_clock_fast(false);
    s_clock_slow = true;
    log_silence(true);
    const char *err = wifi_cpu0_launch(cpu_wifi_bin, cpu_wifi_bin_size,
                                       WIFI_IMG_ADDR);
    log_silence(false);
    /* Whether or not CPU0 got away, the bring-up powered the chip. */
    s_chip_up = true;
    _off_sync();
    if (err) {
        radio_failure23(g_wifi_brought_up?WD_CPU:WD_POWER,0,0);
        return;
    }
    s_running = true;
    s_t0 = s_last_move = get_tmr_ms();
    s_hb = s_stub_hb = 0;
    s_last_step = 0;
    s_task = lv_task_create(_tick, WIFI_TICK_MS, LV_TASK_PRIO_MID, NULL);
    if(!s_task)radio_failure23(WD_TASK,0,0);
#endif
}

/* The chip off, once a test is done with it, or a run going nowhere. */
static lv_res_t _act_off(lv_obj_t *btn)
{
    (void)btn;
    _cx_close();
    _stop();
    autoTry13=afterAuto13=0;
    if(stored13)lv_label_set_text(s_log,join_status15());
    if(s_chip_up)wifi_chip_stop();
    s_chip_up = false;
    _off_sync();                /* nothing left for it to turn off */
    lv_label_set_text(s_title, "#" GUI_HEX_HINT " " ICON_WIFI "#  Radio off");
    _log(GUI_HEX_OK, ICON_OK, "radio off: WLAN back in reset");
    return LV_RES_OK;
}

static lv_res_t _act_scan(lv_obj_t *btn)
{
    (void)btn;
    /* Scan means scan: a picked network is for the run its card started. */
    if(!s_running){
        clear_input13();autoTry13=afterAuto13=0;
        _run();
    }
    return LV_RES_OK;
}

static void _leave(void)
{
    s_pick_ready = false;
    _pw_close();
    _cx_close();
    _stop();
    /* What this visit powered, it puts back. */
    if (s_chip_up) {
        /* Before, not after: the USB console restarts across a screen
         * change and can lose a line written in the gap. */
        gui_uart_puts("gui: wifi: radio off, leaving the screen\n");
        wifi_chip_stop();
        s_chip_up = false;
    }
}

void gui_wifi_scan(void)
{
    s_failure=NULL;
    if(component9!=WIFI_BATCH)batch_elapsed23=0;
    lv_obj_t *win = gui_named_window(setup_wifi23?ICON_WIFI " 连接 Wi-Fi":component9==5?ICON_WIFI " 测试自定义源":component9==WIFI_BATCH?ICON_WIFI " 一键更新":component9==2?ICON_WIFI " 检查更新":nx_install?(component9==3?ICON_WIFI " 更新 NX Boot":component9?ICON_WIFI " 更新 Hekate":ICON_WIFI " 更新 Atmosphere"):ICON_WIFI " 下载文件",ICON_LEFT " 返回");
    gui_set_back(wifi_back11);
    gui_on_leave(_leave);
    s_btn = gui_win_btn(win, ICON_REFRESH " 搜索网络", _act_scan);
    s_off = gui_win_btn(win, ICON_POWER " 断开", _act_off);
    s_diagnose=gui_win_btn(win, ICON_WRENCH " 查看诊断", details23);
    lv_obj_align(s_diagnose,s_off,LV_ALIGN_IN_RIGHT_MID,0,0);
    gui_hide(s_diagnose,true);
    _off_sync();                /* nothing is running yet */

    s_logbuf[0] = 0;        /* the last visit's steps are not this one's */
    lv_obj_t *t = gui_label(win, &gui_font_30, GUI_COL_TEXT, "连接 Wi-Fi");
    lv_obj_set_pos(t, GUI_MARGIN, GUI_TOP + 4);
    s_log = gui_hint(win, GUI_COL1_W, "");
    lv_obj_set_pos(s_log, GUI_MARGIN, LIST_Y);
    lv_label_set_text(s_log,
        setup_wifi23?"选择网络并连接。只验证更新信息，不安装软件。":component9==5?"连接 Wi-Fi 后只验证自定义源的签名清单，不回退到 GitHub。":component9==WIFI_BATCH?"请搜索并连接 Wi-Fi。\n\n自动检查并安装可用更新。\n请保持供电，不要拔卡。":component9==2?"点击右上角的搜索网络。\n\n连接 Wi-Fi 后会检查所有版本，自动更新兼容性数据。":nx_install?"请搜索并连接 Wi-Fi。\n\n连接成功后将自动安装，请勿断电。":"搜索并连接 Wi-Fi 后保存到 SD:/nxboot。");
    gui_divider(win, GUI_DIVIDER_X, GUI_TOP, GUI_CONTENT_H);

    s_title = gui_label(win, &gui_font_30, GUI_COL_TEXT,
                        "#" GUI_HEX_ACCENT " " ICON_WIFI "#  无线网络");
    lv_obj_set_pos(s_title, GUI_COL2_X, GUI_TOP + 4);
    /* Wrapped: the firmware's version string is long and free-form. */
    s_info = gui_label_wrap(win,expert11?&gui_font_mono:&gui_font_20, GUI_COL_HINT, GUI_COL2_W, "");
    lv_obj_set_pos(s_info, GUI_COL2_X, GUI_BOTTOM - 110);

    s_page = gui_page(win, GUI_COL2_X, LIST_Y, GUI_COL2_W,
                      GUI_BOTTOM - 120 - LIST_Y);
    lv_coord_t rw = GUI_COL2_W - GUI_PAGE_SB_W;
    /* Fit off: LVGL 5 fits a scrollable by shifting every child as each
     * row is added, and 64 rows at fixed y overflow lv_coord_t. Sized
     * here, and again in _show_results(). */
    lv_obj_t *scrl = lv_page_get_scrl(s_page);
    lv_cont_set_fit(scrl, false, false);
    lv_obj_set_size(scrl, rw, ROWS_MAX * ROW_H);
    for (u32 i = 0; i < ROWS_MAX; i++) {
        lv_obj_t *r = gui_list_row(s_page, i * ROW_H, rw, ROW_H - 6, _act_row);
        s_row_name[i] = gui_label(r, &gui_font_20, GUI_COL_TEXT, "");
        lv_obj_set_pos(s_row_name[i], 16, 6);
        s_row_sub[i] = gui_label(r, &gui_font_20, GUI_COL_HINT, "");
        lv_obj_set_pos(s_row_sub[i], 16, 34);
        s_row[i] = r;
        gui_hide(r, true);
    }
    s_running = false;
    s_task = NULL;
    retry15=autoTry13=afterAuto13=wantSave13=0;
    s_pick_ready=false;
    _view_forget();
    if(returning23){
        returning23=false;
        if(wifi_issue23.code){present_error23();return;}
    }
    read_prefs14();
    if(!preflight13())return;
    network13_t n;
    begin_saved23();
    int existing15=profile13(&n);
    unreadable15=existing15<0;
    autoTry13=!disabled13&&existing15==1&&setup_wifi23!=2;
    crypto_wipe(&n,sizeof n);
    if(existing15<0)
        lv_label_set_text(s_log,"旧网络记录不可用。请在「网络与时间」的「管理网络」中查看。");
    if(autoTry13||!expert11)_run();

}

void status7(const char*t){lv_label_set_text(s_cx_note,t);gui_refresh_now();}

static const char *URL_LOWER[] = {
    "1","2","3","4","5","6","7","8","9","0","\n",
    "q","w","e","r","t","y","u","i","o","p","\n",
    "a","s","d","f","g","h","j","k","l","Del","\n",
    "ABC","z","x","c","v","b","n","m",".","-","\n",
    "#+=","/","\202取消","\202清空","\203保存","" };
static const char *URL_UPPER[] = {
    "1","2","3","4","5","6","7","8","9","0","\n",
    "Q","W","E","R","T","Y","U","I","O","P","\n",
    "A","S","D","F","G","H","J","K","L","Del","\n",
    "abc","Z","X","C","V","B","N","M","_","+","\n",
    "#+=","/","\202取消","\202清空","\203保存","" };
/* The corner key is the way back, where "#+=" is on the letter maps. */
static const char *URL_SYM[] = {
    "!","@","#","$","%","^","&","*","(",")","\n",
    "-","_","=","+","[","]","{","}",";",":","\n",
    "'","\"",",",".","<",">","/","?","~","`","\n",
    "ABC","\\","|","Del","\n",
    "abc","/","\202取消","\202清空","\203保存","" };


extern void gui_sources14(void);
static lv_obj_t*dialog14,*ta14,*notice14,*button14;
static int mode14;
static lv_res_t url_key14(lv_obj_t*kb,const char*txt){
 int save=!strcmp(txt,"保存");
 if(save||!strcmp(txt,"取消")){
  if(save){
   settings14 c;defaults14(&c);
   const char*v=lv_ta_get_text(ta14);
   if(!url14(&c,v)||!*c.url){lv_label_set_text(notice14,"请填写有效的 HTTPS 地址");return LV_RES_OK;}
   if(!set_source14(3,v,0,0)){lv_label_set_text(notice14,"无法保存，请检查 SD 卡");return LV_RES_OK;}
  }
  lv_group_focus_freeze(gui_group(),false);gui_keypad_grab(false);
  lv_obj_del(dialog14);dialog14=NULL;
  if(save)gui_show(gui_sources14);else lv_group_focus_obj(button14);
  return LV_RES_INV;
 }
 if(!strcmp(txt,"清空"))lv_ta_set_text(ta14,"https://");
 else if(!strcmp(txt,"Del"))lv_ta_del_char(ta14);
 else if(!strcmp(txt,"abc")||!strcmp(txt,"ABC")||!strcmp(txt,"#+=")){
  int corner=mode14==2||!strcmp(txt,"#+=");
  mode14=!strcmp(txt,"ABC")?1:!strcmp(txt,"abc")?0:2;
  lv_btnm_set_map(kb,mode14==1?URL_UPPER:mode14==2?URL_SYM:URL_LOWER);
  _pw_select(kb,corner);
 }else if(txt[0]&&!txt[1])lv_ta_add_char(ta14,(u8)txt[0]);
 return LV_RES_OK;
}
void edit_url14(lv_obj_t*button,const char*url){
 if(dialog14)return;
 button14=button;dialog14=gui_dim();mode14=0;
 lv_obj_t*card=gui_panel(dialog14,PW_X,PW_Y,PW_W,PW_H);
 lv_obj_t*title=gui_label(card,&gui_font_30,GUI_COL_TEXT,"自定义地址");
 lv_obj_set_pos(title,PW_PAD,PW_PAD);
 notice14=gui_label(card,&gui_font_20,GUI_COL_HINT,"保存后启用此地址，地址变化时清除旧令牌");
 lv_obj_align(notice14,NULL,LV_ALIGN_IN_TOP_RIGHT,-PW_PAD,PW_PAD+5);
 ta14=lv_ta_create(card,NULL);lv_ta_set_one_line(ta14,true);
 lv_ta_set_max_length(ta14,191);lv_obj_set_width(ta14,PW_W-2*PW_PAD);
 lv_ta_set_text(ta14,*url?url:"https://");lv_obj_set_pos(ta14,PW_PAD,PW_PAD+50);
 lv_obj_t*kb=lv_btnm_create(card,NULL);lv_btnm_set_map(kb,URL_LOWER);lv_btnm_set_action(kb,url_key14);
 lv_obj_set_size(kb,PW_W-2*PW_PAD,PW_H-PW_KB_Y-PW_PAD);lv_obj_set_pos(kb,PW_PAD,PW_KB_Y);
 lv_group_add_obj(gui_group(),kb);lv_group_focus_obj(kb);
 lv_group_focus_freeze(gui_group(),true);gui_keypad_grab(true);
}
