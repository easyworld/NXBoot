/* Exercise the diagnostic's file decisions and logging with RAM-only files.
 * No hardware, actual WLAN contents, or mounted SD card are required. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef unsigned UINT, FRESULT;
enum { FR_OK, FR_DISK_ERR, FR_NO_FILE=4, FR_NO_PATH, FR_DENIED=7, FR_EXIST };
enum { FA_READ=1, FA_WRITE=2, FA_CREATE_NEW=4, AM_DIR=16 };
static void s_printf(char *dest,const char *fmt,...) {
    va_list args;
    va_start(args,fmt);
    assert(dest);
    vsprintf(dest,fmt,args);
    va_end(args);
}
#define NYX_LOAD_ADDR 0x80000000u
typedef struct { unsigned fsize, fattrib; } FILINFO;
typedef struct {
    char path[48];
    unsigned char bytes[0x20000];
    unsigned size, attr, owned;
} entry;
typedef struct { entry *item; unsigned mode; } FIL;
static entry files[12];
static unsigned char scratch[0x100000], out[0x10000];
static enum { NONE, STAT, OPEN, READ, SHORT, RCLOSE, CREATE, WRITE, PART,
              WCLOSE, CORRUPT, REMOVE, PACK } fault;
static unsigned cases;

static entry *find(const char *p) {
    for (unsigned i=0; i<sizeof files/sizeof files[0]; ++i)
        if (!strcmp(files[i].path,p)) return files+i;
    return NULL;
}
static entry *add(const char *p,unsigned size) {
    assert(!find(p));
    entry *e=find("");
    assert(e && strlen(p)<sizeof e->path);
    memset(e,0,sizeof *e);
    strcpy(e->path,p);
    e->size=size;
    return e;
}
static int writable(const char *p) {
    if (!strcmp(p,"nxboot/d233.tmp") || !strcmp(p,"nxboot/d233a.tmp") ||
        !strcmp(p,"nxboot/d233b.tmp")) return 1;
    return !strncmp(p,"nxboot/d233-",12) && strlen(p)==19 &&
           strspn(p+12,"0123456789")==3 && !strcmp(p+15,".txt");
}
static FRESULT f_stat(const char *p, FILINFO *info) {
    assert(writable(p) || !strcmp(p,"nxboot/gui.bin") ||
           !strcmp(p,"nxboot/wlan_fw.bin") || !strcmp(p,"nxboot/wlan_nvram.txt") ||
           !strcmp(p,"hwtest/wlan_fw.bin") || !strcmp(p,"hwtest/wlan_nvram.txt"));
    if (fault==STAT) return FR_DISK_ERR;
    entry *e=find(p);
    if (!e) return !strncmp(p,"hwtest/",7)?FR_NO_PATH:FR_NO_FILE;
    info->fsize=e->size; info->fattrib=e->attr;
    return FR_OK;
}
static FRESULT f_open(FIL *f,const char *p,unsigned mode) {
    entry *e=find(p);
    if (mode==FA_READ) {
        assert(e);
        if (fault==OPEN) return FR_DENIED;
    } else {
        assert(mode==(FA_WRITE|FA_CREATE_NEW) && writable(p));
        if (e) return FR_EXIST;
        if (fault==CREATE) return FR_DENIED;
        e=add(p,0); e->owned=1;
    }
    f->item=e; f->mode=mode;
    return FR_OK;
}
static FRESULT f_read(FIL *f,void *buf,unsigned len,UINT *n) {
    assert(f->mode==FA_READ && len && len<=f->item->size && len<=sizeof f->item->bytes);
    if (fault==READ) return FR_DISK_ERR;
    *n=len-(fault==SHORT);
    memcpy(buf,f->item->bytes,*n);
    if (fault==CORRUPT) ((unsigned char *)buf)[0]^=1;
    return FR_OK;
}
static FRESULT f_write(FIL *f,const void *buf,unsigned len,UINT *n) {
    assert(f->item->owned && len && len<sizeof f->item->bytes);
    if (fault==WRITE) return FR_DISK_ERR;
    *n=f->item->size=len-(fault==PART);
    memcpy(f->item->bytes,buf,*n);
    return FR_OK;
}
static FRESULT f_close(FIL *f) {
    return (f->mode==FA_READ?fault==RCLOSE:fault==WCLOSE)?FR_DISK_ERR:FR_OK;
}
static FRESULT f_unlink(const char *p) {
    entry *e=find(p);
    assert(e && e->owned && writable(p));
    if (fault==REMOVE) return FR_DENIED;
    e->path[0]=0;
    return FR_OK;
}
/* The actual parser and chip code are outside this IO harness. */
static unsigned wlanfw_nvram_binary(const unsigned char *in,unsigned size,
                                    unsigned char *dst,unsigned cap) {
    assert(in && size>=64 && cap>=8);
    memset(dst,0,8);
    return fault==PACK?0:8;
}
#include "../hw/gui/diag_io233.h"
wifi_issue23_t wifi_issue23;
char wifi_cache_warning23[160];

static void reset(void) {
    memset(files,0,sizeof files);
    fault=NONE;
    free_index233=1;
    begin233(0);
    r233.card=1;
    ++cases;
}
static entry *sample(unsigned pair,unsigned slot) {
    entry *e=add(paths233[pair][slot],slot?64:0x20000);
    if (slot) strcpy((char *)e->bytes,"NVRAMRev=PRIVATE_CANARY");
    else {
        strcpy((char *)e->bytes,"DBPP_PRIVATE_CANARY");
        strcpy((char *)e->bytes+2048,"4356a3-roml");
    }
    return e;
}
static void check_cache(unsigned code,unsigned chosen) {
    cache233(scratch,out);
    assert(r233.cache==code && r233.chosen==chosen);
    assert(r233.packed==(chosen?8u:0u));
    for (unsigned i=0;i<sizeof nv233;i++) assert(!nv233[i]);
}
static void cache_tests(void) {
    reset(); check_cache(10,0);
    assert(r233.radio==99 && r233.gui.status==F_MISSING);
    reset(); sample(0,0); sample(1,1); check_cache(11,0);
    reset(); sample(0,1); sample(1,0); check_cache(11,0);
    reset(); sample(0,0)->size=0; check_cache(13,0);
    reset(); sample(0,0)->size=sizeof scratch+1; check_cache(13,0);
    reset(); sample(0,1)->size=sizeof nv233+1; check_cache(13,0);
    reset(); sample(1,1)->attr=AM_DIR; check_cache(16,0);
    reset(); sample(0,0)->bytes[0]=0; check_cache(14,0);
    reset(); sample(0,0)->bytes[2048]=0; check_cache(14,0);
    reset(); sample(0,1)->bytes[0]=0; check_cache(14,0);
    reset(); sample(0,1); fault=PACK; check_cache(15,0);
    reset(); sample(1,0); sample(1,1); check_cache(0,2);
    reset(); sample(0,0)->size=0; sample(1,0); sample(1,1); check_cache(0,2);
    assert(r233.file[0][0].status==F_SIZE);
    reset(); sample(0,0); sample(0,1); sample(1,1); check_cache(0,1);
    assert(r233.file[1][1].status==F_SKIP);
    reset(); add("nxboot/gui.bin",16); check_cache(10,0);
    assert(r233.gui.status==F_SIZE);
    reset(); add("nxboot/gui.bin",32); check_cache(10,0);
    assert(r233.gui.status==F_FORMAT);
    reset(); unsigned head[]={0,0x55475748u,NYX_LOAD_ADDR+32,NYX_LOAD_ADDR,0x3431584eu,0x3332584eu,0x00170200};
    memcpy(add("nxboot/gui.bin",32)->bytes,head,sizeof head);
    check_cache(10,0); assert(r233.gui.status==F_OK233);
    assert(r233.gui_version==0x00170200 && report_text233()>0 && strstr(log_buf233,"gui_version=0.23.2\r\n"));
    const unsigned failures[]={F_STAT,F_OPEN,F_READ,F_SHORT,F_CLOSE};
    for (unsigned i=0;i<5;i++) {
        reset(); sample(0,0); fault=STAT+i; check_cache(12,0);
        assert(r233.file[0][0].status==failures[i]);
    }
}
static void sd_tests(void) {
    reset(); check_sd233();
    assert(!r233.sd && !find(temps233[0]));
    reset(); entry *old=add(temps233[0],1); old->bytes[0]=42;
    check_sd233(); assert(!r233.sd && old->bytes[0]==42 && !find(temps233[1]));
    reset(); for (unsigned i=0;i<3;i++) add(temps233[i],1);
    check_sd233(); assert(r233.sd==29 && r233.fr==FR_EXIST);
    const unsigned problems[]={CREATE,WRITE,PART,WCLOSE,READ,CORRUPT,REMOVE};
    const unsigned codes[]={21,22,22,23,24,25,26};
    for (unsigned i=0;i<7;i++) {
        reset(); fault=problems[i]; check_sd233();
        assert(r233.sd==codes[i]);
        assert((find(temps233[0])!=NULL)==(fault==REMOVE));
    }
}
static void log_tests(void) {
    unsigned fr;
    reset(); r233.card=0;
    assert(log233(&fr)==20 && !*log_name233);
    reset(); sample(0,0); sample(0,1); check_cache(0,1); check_sd233();
    entry *old=add("nxboot/d233-001.txt",1); old->bytes[0]=42;
    assert(!log233(&fr) && !fr && old->bytes[0]==42);
    assert(!strcmp(log_name233,"nxboot/d233-002.txt"));
    assert(!strstr(log_buf233,"PRIVATE_CANARY") && strstr(log_buf233,"source=nxboot"));
    assert(strstr(log_buf233,"radio=R99 not_run") && strstr(log_buf233,"sd=D00"));
    assert(!strstr(log_buf233,"scan_phase="));
    assert(!strcmp((char *)find(log_name233)->bytes,log_buf233));
    r233.radio=1;
    assert(!log233(&fr) && !strcmp(log_name233,"nxboot/d233-003.txt"));
    assert(strstr((char *)find("nxboot/d233-002.txt")->bytes,"radio=R99"));
    assert(strstr((char *)find(log_name233)->bytes,"radio=R01"));
    reset(); free_index233=999;
    assert(!log233(&fr) && !strcmp(log_name233,"nxboot/d233-999.txt"));
    assert(log233(&fr)==29 && !*log_name233);
    reset(); fault=CORRUPT;
    assert(log233(&fr)==25 && !*log_name233 && !find("nxboot/d233-001.txt"));
    reset(); fault=PART;
    assert(log233(&fr)==22 && !*log_name233 && !find("nxboot/d233-001.txt"));
    reset(); begin233(0xffffffffu);
    assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,"model=Unknown"));
}
static void public_error_tests(void) {
    static const char *expected[]={
        "PRIVATE_CANARY", "No SD card", "eMMC did not initialise",
        "no SYSTEM partition in GPT", "SYSTEM: sector 0 unreadable",
        "SYSTEM: no boot sector", "out of memory", "no firmware start",
        "no NVRAM text", "firmware or NVRAM size not plausible"
    };
    static const char *phases[]={
        "从系统准备无线文件","访问 SD 卡","准备内置存储","查找系统分区",
        "读取系统卷","识别系统卷","申请工作内存","识别无线固件","识别无线配置","检查文件大小"
    };
    char unsafe[128],field[128];
    assert(public_progress23(NULL)==0 && public_failure23(NULL,0)==0);
    assert(public_progress23("Source: local SYSTEM")==1);
    assert(public_progress23("opening SYSTEM on the eMMC")==2);
    assert(public_progress23("finding firmware and NVRAM")==3);
    assert(!public_progress23("opening SYSTEM on the eMMC PRIVATE_CANARY"));
    assert(!public_progress23("PRIVATE_CANARY\nfinding firmware and NVRAM"));
    assert(!strcmp(progress_label23(999),"无可用进度"));
    assert(!strcmp(public_detail23(~0u)->code,"W04-00"));
    for(unsigned i=0;i<sizeof expected/sizeof expected[0];i++){
        const char *why=expected[i];
        unsigned size=strlen(why)+1;
        assert(public_failure23(why,size)==i);
        assert(!public_failure23(why,size-1));
        memset(unsafe,'x',sizeof unsafe);
        memcpy(unsafe,why,size-1);
        assert(!public_failure23(unsafe,sizeof unsafe));
        snprintf(unsafe,sizeof unsafe,"%s\r\nPRIVATE_CANARY=token",why);
        assert(!public_failure23(unsafe,sizeof unsafe));
        wifi_issue23=(wifi_issue23_t){.code=WD_RESOURCE,.elapsed=193,
            .resource={public_failure23(why,size),public_progress23("finding firmware and NVRAM")}};
        const wifi_detail23_t *d=public_detail23(wifi_issue23.resource.detail);
        assert(!strcmp(d->phase,phases[i]));
        assert(report_text233()<sizeof log_buf233);
        snprintf(field,sizeof field,"detail_code=W04-%02u\r\n",i);
        assert(strstr(log_buf233,"build=0.23.3-R4\r\n") && strstr(log_buf233,field));
        snprintf(field,sizeof field,"phase=%s\r\nreason=%s\r\n",d->phase,d->reason);
        assert(strstr(log_buf233,field) && strstr(log_buf233,"last_public_phase=查找固件和配置"));
        assert(!strstr(log_buf233,why) && !strstr(log_buf233,"PRIVATE_CANARY"));
        assert(!strstr(log_buf233,"finding firmware and NVRAM"));
        assert(strstr(log_buf233,"foreground=W04 driver=not_started elapsed_ms=193"));
    }
    unsigned fr;
    snprintf(unsafe,sizeof unsafe,"out of memory: PRIVATE_CANARY https://private.test\r\nreason=spoof");
    wifi_issue23.resource=(wifi_resource23_t){public_failure23(unsafe,sizeof unsafe),public_progress23(unsafe)};
    assert(!log233(&fr));
    const char *saved=(const char *)find(log_name233)->bytes;
    assert(strstr(saved,"detail_code=W04-00") && strstr(saved,"last_public_phase=无可用进度"));
    assert(!strstr(saved,"PRIVATE_CANARY") && !strstr(saved,"spoof") && !strstr(saved,"private.test"));
    wifi_issue23=(wifi_issue23_t){.code=WD_CACHE};
    assert(report_text233()<sizeof log_buf233 && !strstr(log_buf233,"detail_code="));
    wifi_issue23=(wifi_issue23_t){0};
    assert(report_text233()<sizeof log_buf233 && !strstr(log_buf233,"last_public_phase="));
    wifi_issue23=(wifi_issue23_t){.code=WD_RESOURCE};
    for(unsigned i=1;i<sizeof resource_details23/sizeof resource_details23[0];i++){
        const char *msg=resource_details23[i].match;
        assert(strlen(msg)<sizeof wifi_issue23.loader_error);
        capture_loader23(&wifi_issue23,-1,msg,strlen(msg)+1);
        assert(wifi_issue23.resource.detail==i);
        assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,msg));
        assert(strstr(log_buf233,"loader_rc=-1\r\nloader_error="));
    }
    capture_loader23(&wifi_issue23,-2,"43 NCAs, none decoded",128);
    assert(wifi_issue23.resource.detail==28 && report_text233()<sizeof log_buf233);
    assert(strstr(log_buf233,"loader_rc=-2\r\nloader_error=43 NCAs, none decoded\r\n"));
    capture_loader23(&wifi_issue23,-1,"no wlan NCA in 12 decoded",128);
    assert(wifi_issue23.resource.detail==29);
    capture_loader23(&wifi_issue23,-1,"prod.keys unable to read key_area_key_example_01",128);
    assert(report_text233()<sizeof log_buf233);
    assert(strstr(log_buf233,"commit=" NXBOOT_REVISION "\r\n"));
    assert(strstr(log_buf233,"loader_error=prod.keys unable to read key_area_key_example_01\r\n"));
    assert(strstr(log_buf233,"detail_code=W04-30\r\n"));
    assert(wifi_issue23.resource.detail==30 && strstr(wifi_issue23.loader_error,"key_area_key_example_01"));
    const char *unknown="new error #7: unexpected sector 123 (100%) rc=-5";
    capture_loader23(&wifi_issue23,-1,unknown,128);
    assert(!wifi_issue23.resource.detail && !strcmp(wifi_issue23.loader_error,unknown));
    assert(!log233(&fr));
    saved=(const char *)find(log_name233)->bytes;
    assert(strstr(saved,unknown) && strstr(saved,"loader_log=mask-only"));
    const char *samples[]={
        "new error password=\"PRIVATE_CANARY here\" rc=-1",
        "new error Authorization: Bearer PRIVATE_CANARY rc=-1",
        "new error https://usr:PRIVATE_CANARY@host/path?token=PRIVATE_CANARY&x=3 rc=-1",
        "new error ssid=PRIVATE_CANARY space rc=-1",
        "new error {\"api_key\":\"PRIVATE_CANARY\"} rc=-1",
        "new error key_area_key_test_01=PRIVATE_CANARY rc=-1",
        "new error 0123456789abcdef0123456789abcdef 12:34:56:78:9a:bc rc=-1",
        "new error\r\nreason=spoof token=PRIVATE_CANARY rc=-1"
    };
    for(unsigned i=0;i<sizeof samples/sizeof *samples;i++){
        capture_loader23(&wifi_issue23,-1,samples[i],128);
        const char *v=wifi_issue23.loader_error;
        assert(strstr(v,"new error") && strstr(v,"rc=-1") && strstr(v,"***"));
        assert(!strstr(v,"PRIVATE_CANARY")&&!strstr(v,"0123456789")&&!strstr(v,"12:34:56")&&!strchr(v,'\n'));
        assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,v));
    }
    memset(unsafe,'X',sizeof unsafe);
    capture_loader23(&wifi_issue23,-1,unsafe,sizeof unsafe);
    assert(strlen(wifi_issue23.loader_error)==sizeof unsafe);
    assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,wifi_issue23.loader_error));
    char maximum[LOADER_CAP23];
    memset(maximum,'X',sizeof maximum);
    strcpy(maximum+sizeof maximum-5,"TAIL");
    strcpy(wifi_cache_warning23,"nxboot/wlan_fw.tmp: write fr=1");
    capture_loader23(&wifi_issue23,-1,maximum,sizeof maximum);
    assert(!log233(&fr));
    saved=(const char *)find(log_name233)->bytes;
    assert(strstr(saved,maximum) && strstr(saved,"loader_detail=split-512"));
    assert(strstr(saved,"cache_warning=nxboot/wlan_fw.tmp: write fr=1"));
    wifi_cache_warning23[0]=0;
    const char *split="no Contents/registered | lookup registered: cluster read failed";
    capture_loader23(&wifi_issue23,-1,split,strlen(split)+1);
    assert(wifi_issue23.resource.detail==11 && !strcmp(wifi_issue23.loader_error,split));
    assert(public_progress23("lookup Contents/registered")==9);
    puts("PASS 511-byte file roundtrip, cache warning, split directory reason and category");
    puts("PASS unknown text export, control characters, 128-byte input and sensitive values");
    capture_loader23(&wifi_issue23,-1,"",1);
    assert(!strcmp(wifi_issue23.loader_error,"[empty]"));
    puts("PASS R4 loader diagnostics, signed codes, redaction and dynamic counts");
    puts("PASS nine fixed W04 classifications, fallback, progress, truncation, injection, privacy and retry isolation");
}
int main(void) {
    cache_tests(); sd_tests(); log_tests();
    reset(); check_cache(10,0);
    wifi_io23_t before={.emmc_ready=1,.sd_ready=1,.emmc_init=5,.sd_init=1,.emmc_rw=65535,.sd_rw=2,.retries=20};
    wifi_io23_t after=before;
    wifi_issue23=(wifi_issue23_t){.code=WD_RESOURCE,.elapsed=190,.io=wifi_io_change23(before,after)};
    assert(report_text233()<sizeof log_buf233);
    assert(strstr(log_buf233,"radio=R99 not_run")&&!strstr(log_buf233,"stage=0 result=0"));
    assert(strstr(log_buf233,"emmc_ready=1 init_fail_delta=0 rw_fail_delta=0"));
    assert(strstr(log_buf233,"sd_ready=1 init_fail_delta=0 rw_fail_delta=0"));
    assert(strstr(log_buf233,"shared_retry_delta=0") && strstr(log_buf233,"未记录到新的存储错误"));
    after.retries+=2;
    wifi_issue23.io=wifi_io_change23(before,after);
    assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,"shared_retry_delta=2"));
    assert(strstr(log_buf233,"设备未确定"));
    after.emmc_rw=1;
    wifi_issue23.io=wifi_io_change23(before,after);
    assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,"emmc_ready=1 init_fail_delta=0 rw_fail_delta=2"));
    assert(strstr(log_buf233,"内置存储记录到错误"));
    after.sd_init++;
    assert(strstr(wifi_io_status23(wifi_io_change23(before,after)),"两处存储"));
    after.emmc_rw=before.emmc_rw;
    assert(strstr(wifi_io_status23(wifi_io_change23(before,after)),"SD 卡记录到错误"));
    after.emmc_ready=0;
    assert(strstr(wifi_io_status23(wifi_io_change23(before,after)),"内置存储未就绪"));
    r233.radio=1; r233.step=12;
    assert(report_text233()<sizeof log_buf233);
    assert(strstr(log_buf233,"foreground=W04 driver=not_started elapsed_ms=190"));
    assert(strstr(log_buf233,"emmc_ready=1 init_fail_delta=0 rw_fail_delta=2"));
    assert(strstr(log_buf233,"stop=2/7") && strstr(log_buf233,"phase=从系统准备无线文件"));
    assert(strstr(log_buf233,"radio=R01 stage=12") && strstr(log_buf233,"cache=C10"));
    assert(!strstr(log_buf233,"prod.keys") && !strstr(log_buf233,"PRIVATE_CANARY"));
    wifi_issue23=(wifi_issue23_t){.code=WD_DRIVER+WIFI_E_CHIPID,.step=4,.result=4};
    assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,"foreground=W24 stage=4 result=4"));
    assert(!strstr(log_buf233,"emmc_ready="));
    for(unsigned i=1;i<=WIFI_E_SCANTIME;i++){
        unsigned c=wifi_driver_issue23(i);
        assert(c==WD_DRIVER+i && strcmp(wifi_reason23(c),wifi_reason23(0)));
        r233.radio=38;r233.step=i;r233.rc=i;
        assert(report_text233()<sizeof log_buf233 && strstr(log_buf233,"scan_issue=W"));
    }
    assert(!wifi_driver_issue23(WIFI_OK) && !wifi_driver_issue23(WIFI_E_JOIN));
    assert(!strcmp(wifi_phase23(WD_TIMEOUT,WIFI_ST_BOOT),"启动芯片固件"));
    assert(wifi_row23(WD_SD,0)==0 && wifi_row23(WD_EMPTY,0)==1);
    assert(wifi_row23(WD_IO,0)==1 && wifi_row23(WD_CONFIG,0)==2);
    assert(wifi_row23(WD_TIMEOUT,0)==3 && wifi_row23(WD_FAULT,WIFI_ST_BOOT)==4);
    assert(wifi_row23(WD_TIMEOUT,WIFI_ST_UP)==5 && wifi_row23(WD_TIMEOUT,WIFI_ST_SCAN)==6);
    assert(wifi_row23(WD_DRIVER+WIFI_E_FWUP,0)==4);
    assert(wifi_row23(WD_DRIVER+WIFI_E_RINGS,0)==5);
    assert(wifi_row23(WD_DRIVER+WIFI_E_SCAN,0)==6);
    for(unsigned rc=WIFI_E_IOCTL;rc<=WIFI_E_FWERR;rc++){
        assert(wifi_scan_result23(WIFI_ST_UP,rc)==39);
        assert(wifi_scan_result23(WIFI_ST_SCAN,rc)==40);
        assert(wifi_row23(wifi_load_issue23(WIFI_ST_UP,rc),WIFI_ST_UP)==5);
        assert(wifi_row23(wifi_load_issue23(WIFI_ST_SCAN,rc),WIFI_ST_SCAN)==6);
        assert(!wifi_load_issue23(WIFI_ST_JOIN,rc));
        assert(!wifi_load_issue23(WIFI_ST_NET,rc));
    }
    assert(!strcmp(wifi_step23(9999),"阶段未知"));
    assert(wifi_scan_result23(WIFI_ST_DONE,0)==0);
    assert(wifi_scan_result23(WIFI_ST_CHIPID,WIFI_E_CHIPID)==37);
    assert(wifi_scan_result23(WIFI_ST_DOWNLOAD,WIFI_E_VERIFY)==38);
    assert(!strcmp(wifi_reason23(WD_DRIVER+WIFI_E_VERIFY),"写入芯片后读回不一致"));
    puts("PASS independent foreground issue, storage counter snapshots and wrap, privacy, chip and scan stages");
    printf("PASS %u diagnostic IO cases (RAM mock)\n",cases);
    reset(); public_error_tests();
    return 0;
}
