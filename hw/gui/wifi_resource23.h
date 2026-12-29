/* Match messages only to select the localized title and phase. */
#pragma once

typedef struct {
    unsigned detail, progress;
} wifi_resource23_t;

typedef struct {
    const char *match, *code, *phase, *reason;
} wifi_detail23_t;
static const wifi_detail23_t resource_details23[]={
    {NULL,                               "W04-00","从系统准备无线文件","未能确认具体原因"},
    {"No SD card",                       "W04-01","访问 SD 卡","未检测到 SD 卡"},
    {"eMMC did not initialise",          "W04-02","准备内置存储","内置存储初始化失败"},
    {"no SYSTEM partition in GPT",       "W04-03","查找系统分区","分区表中未找到 SYSTEM"},
    {"SYSTEM: sector 0 unreadable",      "W04-04","读取系统卷","无法读取系统卷起始扇区"},
    {"SYSTEM: no boot sector",           "W04-05","识别系统卷","未识别到有效的引导扇区"},
    {"out of memory",                    "W04-06","申请工作内存","可用内存不足"},
    {"no firmware start",                "W04-07","识别无线固件","未识别到无线固件起始位置"},
    {"no NVRAM text",                    "W04-08","识别无线配置","未找到 NVRAM 配置文本"},
    {"firmware or NVRAM size not plausible","W04-09","检查文件大小","固件或配置大小超出范围"},
    {"SYSTEM: not FAT32 (BIS key?)", "W04-10","识别系统卷","系统卷格式检查失败"},
    {"no Contents/registered", "W04-11","查找系统文件","未找到系统目录"},
    {"Partial/invalid cache. Files kept.", "W04-12","检查缓存文件","缓存文件不完整"},
    {"No local prod.keys or cache", "W04-13","读取本地文件","未找到本地文件"},
    {"Cannot read local prod.keys", "W04-14","读取本地文件","无法读取本地文件"},
    {"Local key file read failed", "W04-15","读取本地文件","读取本地文件失败"},
    {"prod.keys unable to read bis_key_02", "W04-16","读取本地文件","未能读取本地文件所需项"},
    {"prod.keys unable to read header_key", "W04-17","读取本地文件","未能读取本地文件所需项"},
    {"wlan NCA: odd ExeFS layout", "W04-18","读取 ExeFS","ExeFS 格式异常"},
    {"security engine: key area", "W04-19","读取 ExeFS","系统资源处理失败"},
    {"cannot read the ExeFS", "W04-20","读取 ExeFS","无法读取 ExeFS"},
    {"ExeFS header too large", "W04-21","读取 ExeFS","ExeFS 文件头过大"},
    {"ExeFS is not a PFS0 with main (wrong key area key?)", "W04-22","读取 ExeFS","ExeFS 文件头检查失败"},
    {"main is not an NSO", "W04-23","读取 main","main 格式异常"},
    {"cannot read main's .data", "W04-24","读取 main","无法读取数据"},
    {"main's .data won't unpack", "W04-25","读取 main","数据解压失败"},
    {"no DBPP marker", "W04-26","识别无线固件","未找到固件标记"},
    {"no 4356a3-roml version string", "W04-27","识别无线固件","未找到固件版本"},
    {"NCAs, none decoded", "W04-28","查找无线文件","未能识别系统文件"},
    {"no wlan NCA", "W04-29","查找无线文件","未找到无线文件"},
    {"prod.keys unable to read key_area_key_[redacted]", "W04-30","读取本地文件","未能读取本地文件所需项"}
};
#define RESOURCE_COUNT23 (sizeof resource_details23 / sizeof resource_details23[0])

/* Exact whole-message matches only. No substring matches or parsing of
 * variable fields. A missing terminator in the result buffer is rejected. */
static inline unsigned public_failure23(const char *msg, unsigned cap){
    if(!msg)return 0;
    unsigned n=0;
    while(n<cap && msg[n])n++;
    if(!n||n==cap)return 0;
    for(unsigned i=1;i<RESOURCE_COUNT23;i++){
        const char *match=resource_details23[i].match;
        if(strlen(match)==n && !memcmp(msg,match,n))return i;
    }
    return 0;
}

static inline const wifi_detail23_t *public_detail23(unsigned id){
    return &resource_details23[id<RESOURCE_COUNT23?id:0];
}
#undef RESOURCE_COUNT23

/* An observed progress message is not a verdict, nor proof of success. */
static inline unsigned public_progress23(const char *line){
    if(!line)return 0;
    if(!strcmp(line,"mount SYSTEM"))return 7;
    if(!strcmp(line,"lookup Contents"))return 8;
    if(!strcmp(line,"lookup Contents/registered"))return 9;
    if(!strcmp(line,"looking for the wlan NCA"))return 4;
    if(!strcmp(line,"reading the ExeFS"))return 5;
    if(!strcmp(line,"unpacking main's .data"))return 6;
    if(!strcmp(line,"Source: local SYSTEM"))return 1;
    if(!strcmp(line,"opening SYSTEM on the eMMC"))return 2;
    if(!strcmp(line,"finding firmware and NVRAM"))return 3;
    return 0;
}
static inline const char *progress_label23(unsigned n){
    switch(n){
    case 1:return "选择系统来源";
    case 2:return "打开系统卷";
    case 3:return "查找固件和配置";
    case 4:return "查找无线文件";
    case 5:return "读取 ExeFS";
    case 6:return "读取 main";
    case 7:return "识别系统卷";
    case 8:return "查找 Contents";
    case 9:return "查找 Contents/registered";
    default:return "无可用进度";
    }
}
