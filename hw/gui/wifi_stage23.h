#pragma once
#include "wifi_mask23.h"
#include "../wifi_mbox.h"
#include "wifi_resource23.h"

/* Public device state and 16-bit BDK counters only. The shared transfer
 * loop counts retries for BOTH devices in the SD retry slot. */
typedef struct {
    unsigned emmc_ready,sd_ready;
    unsigned short emmc_init,emmc_rw,sd_init,sd_rw,retries;
} wifi_io23_t;
static inline wifi_io23_t wifi_io_change23(wifi_io23_t before,wifi_io23_t after){
    after.emmc_init-=before.emmc_init;
    after.emmc_rw-=before.emmc_rw;
    after.sd_init-=before.sd_init;
    after.sd_rw-=before.sd_rw;
    after.retries-=before.retries;
    return after;
}
static inline const char *wifi_io_status23(wifi_io23_t io){
    if(!io.emmc_ready&&!io.sd_ready)return "内置存储和 SD 卡未就绪";
    if(!io.emmc_ready)return "内置存储未就绪";
    if(!io.sd_ready)return "SD 卡未就绪";
    if((io.emmc_init||io.emmc_rw)&&(io.sd_init||io.sd_rw))return "两处存储均记录到错误";
    if(io.emmc_init||io.emmc_rw)return "内置存储记录到错误";
    if(io.sd_init||io.sd_rw)return "SD 卡记录到错误";
    if(io.retries)return "存储有重试，设备未确定";
    return "未记录到新的存储错误";
}
#define LOADER_CAP23 512u
typedef struct {
    unsigned code, step, result, elapsed;
    wifi_io23_t io;
    wifi_resource23_t resource;
    int loader_rc;
    char loader_error[LOADER_CAP23+1];
} wifi_issue23_t;
/* Classification never decides which messages may be displayed. */
static inline void capture_loader23(wifi_issue23_t *e,int rc,const char *why,unsigned cap){
    e->loader_rc=rc;
    unsigned n=0;
    if(why)while(n<cap && why[n])n++;
    const char *original=why;
    unsigned total=n;
    char title[100];
    for(unsigned i=0;i+2<n && i<sizeof title-1;i++){
        if(!memcmp(why+i," | ",3)){
            memcpy(title,why,i);title[i]=0;why=title;cap=i+1;n=i;break;
        }
    }
    unsigned id=public_failure23(why,cap);
    if(!id && n && n<cap && n<sizeof e->loader_error){
        const char *prefix="no wlan NCA in ";
        unsigned start=n>=strlen(prefix)&&!memcmp(why,prefix,strlen(prefix))?strlen(prefix):0;
        unsigned end=start;
        while(why[end]>='0'&&why[end]<='9')end++;
        if(end>start && end-start<=10 && !strcmp(why+end,start?" decoded":" NCAs, none decoded")){
            id=start?29:28;
        }else{
            const char *missing="prod.keys unable to read key_area_key_";
            if(n>=strlen(missing)&&!memcmp(why,missing,strlen(missing))){
                id=30;
            }
        }
    }
    e->resource.detail=id;
    why=original;n=total;
    if(!n){strcpy(e->loader_error,"[empty]");return;}
    if(n>=sizeof e->loader_error)n=sizeof e->loader_error-1;
    memcpy(e->loader_error,why,n);
    e->loader_error[n]=0;
    mask_loader23(e->loader_error);
}
extern wifi_issue23_t wifi_issue23;

enum {
    WD_SD=1, WD_PAIR, WD_EMPTY, WD_RESOURCE, WD_CACHE,
    WD_CONFIG, WD_SIZE, WD_IMAGE, WD_POWER, WD_CPU,
    WD_FAULT, WD_TIMEOUT, WD_TASK, WD_IO,
    WD_DRIVER=20
};

/* Cache metadata is an observation, not proof of what a provider did. */
static inline const char *wifi_reason23(unsigned code){
    switch(code){
    case WD_SD:       return "挂载 SD 卡失败";
    case WD_PAIR:     return "无线缓存文件不完整";
    case WD_EMPTY:    return "无线资源未就绪";
    case WD_RESOURCE: return "未能准备系统无线文件";
    case WD_CACHE:    return "无线缓存加载失败";
    case WD_CONFIG:   return "无线配置转换失败";
    case WD_SIZE:     return "无线固件长度异常";
    case WD_IMAGE:    return "无线驱动程序不可用";
    case WD_POWER:    return "无线供电或 PCIe 初始化失败";
    case WD_CPU:      return "启动无线处理器失败";
    case WD_FAULT:    return "无线处理器异常";
    case WD_TIMEOUT:  return "无线处理器响应超时";
    case WD_TASK:     return "创建无线检测任务失败";
    case WD_IO:       return "查询无线缓存失败";
    case WD_DRIVER+WIFI_E_NOLINK:   return "PCIe 未识别无线芯片";
    case WD_DRIVER+WIFI_E_BAR:      return "分配芯片地址失败";
    case WD_DRIVER+WIFI_E_WINDOW:   return "设置芯片访问窗口失败";
    case WD_DRIVER+WIFI_E_CHIPID:   return "读取芯片型号失败";
    case WD_DRIVER+WIFI_E_EROM:     return "识别无线核心失败";
    case WD_DRIVER+WIFI_E_RAM:      return "无线芯片内存检查失败";
    case WD_DRIVER+WIFI_E_INPUT:    return "固件或配置未就绪";
    case WD_DRIVER+WIFI_E_VERIFY:   return "写入芯片后读回不一致";
    case WD_DRIVER+WIFI_E_FWUP:     return "无线固件启动超时";
    case WD_DRIVER+WIFI_E_SHARED:   return "共享内存初始化失败";
    case WD_DRIVER+WIFI_E_RINGS:    return "无线收发队列初始化失败";
    case WD_DRIVER+WIFI_E_IOCTL:    return "无线控制命令超时";
    case WD_DRIVER+WIFI_E_FWERR:    return "无线芯片拒绝控制命令";
    case WD_DRIVER+WIFI_E_SCAN:     return "搜索网络失败";
    case WD_DRIVER+WIFI_E_SCANTIME: return "搜索网络超时";
    default: return "未记录加载错误";
    }
}

static inline const char *wifi_step23(unsigned n){
    static const char *const stages[]={
        "等待处理器启动","启动驱动","PCIe 识别","分配芯片地址","读取芯片型号",
        "识别无线核心","暂停无线核心","复位芯片","检查芯片内存","写入并核对固件",
        "启动芯片固件","检查共享内存","建立收发队列","发送控制命令","开启无线电",
        "搜索网络","关联网络","等待认证","验证连接","网络通信","完成"
    };
    return n<sizeof stages/sizeof stages[0]?stages[n]:"阶段未知";
}
static inline unsigned wifi_driver_issue23(unsigned result){
    return result>WIFI_OK && result<=WIFI_E_SCANTIME ? WD_DRIVER+result : 0;
}
static inline int wifi_file_stage23(unsigned code){
    return (code>=WD_SD && code<=WD_IMAGE)||code==WD_IO;
}
/* Control commands also run while joining. Those errors must reach the
 * existing connection UI, retry and alternate-network handling. */
static inline unsigned wifi_load_issue23(unsigned step,unsigned result){
    return step<WIFI_ST_JOIN?wifi_driver_issue23(result):0;
}
/* The six public boundaries before a network can be selected. The last
 * row is only reached when the scan really ran. Never treat a raw PCIe
 * stub stage as the identically numbered WLAN driver stage. */
static inline unsigned wifi_row23(unsigned code,unsigned step){
    if(code==WD_SD)return 0;
    if((code>=WD_PAIR&&code<=WD_CACHE)||code==WD_IO)return 1;
    if(code>=WD_CONFIG&&code<=WD_IMAGE)return 2;
    if(code==WD_POWER||code==WD_CPU||code==WD_TASK)return 3;
    if(code>WD_DRIVER){
        unsigned reason=code-WD_DRIVER;
        if(step==WIFI_ST_SCAN)return 6;
        if(reason<=WIFI_E_RAM)return 3;
        if(reason<=WIFI_E_FWUP)return 4;
        if(reason<=WIFI_E_FWERR)return 5;
        return 6;
    }
    if(step<WIFI_ST_DOWNLOAD)return 3;
    if(step<WIFI_ST_SHARED)return 4;
    return step<WIFI_ST_SCAN?5:6;
}
/* R37 to R40 correspond to the last four rows on the failure page. */
static inline unsigned wifi_scan_result23(unsigned step,unsigned result){
    if(!result)return 0;
    unsigned code=wifi_driver_issue23(result);
    return code?37+(wifi_row23(code,step)-3):40;
}
static inline const char *wifi_phase23(unsigned code,unsigned step){
    if(code==WD_SD)return "读取 SD 卡";
    if(code==WD_PAIR||code==WD_EMPTY||code==WD_IO)return "检查无线缓存";
    if(code==WD_RESOURCE)return "从系统准备无线文件";
    if(code==WD_CACHE)return "从 SD 卡准备无线文件";
    if(code==WD_CONFIG||code==WD_SIZE||code==WD_IMAGE)return "准备驱动输入";
    if(code==WD_POWER||code==WD_CPU||code==WD_TASK)return "启动无线硬件";
    return wifi_step23(step);
}
