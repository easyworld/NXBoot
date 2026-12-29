/* NX Boot 0.23.3 diagnostic. Only fixed, non-secret SD paths are in scope. */
#pragma once
#include "build_revision.h"
#include "wifi_stage23.h"
enum file_state { F_OK233, F_MISSING, F_STAT, F_DIR, F_SIZE, F_OPEN, F_READ, F_SHORT, F_CLOSE, F_FORMAT, F_PACK, F_SKIP };
static const char *const states[]={"OK","ABSENT","STAT","DIRECTORY","SIZE","OPEN","READ","SHORT","CLOSE","FORMAT","NVRAM_PACK","SKIP"};
typedef struct {unsigned status,fr,bytes;} item233;
typedef struct {
    item233 file[2][2],gui;
    unsigned sd,fr,chosen,cache,packed;
    unsigned hw,radio,step,rc,aps,ms,card,gui_version;
} report233;
static report233 r233;
static const char *const model233[]={"Switch / Icosa (Erista)","Switch / Iowa (Mariko)","Switch Lite / Hoag","Switch OLED / Aula","Unknown"};
static const char *const paths233[2][2]={{"nxboot/wlan_fw.bin","nxboot/wlan_nvram.txt"},{"hwtest/wlan_fw.bin","hwtest/wlan_nvram.txt"}};
static const char *const source233[]={"none","nxboot","hwtest"};
static const char *const temps233[]={"nxboot/d233.tmp","nxboot/d233a.tmp","nxboot/d233b.tmp"};
extern char wifi_cache_warning23[160];
static char log_name233[40],log_buf233[4096];
static unsigned char tx233[4096],rx233[4096];
static int free_index233=1;

static unsigned file233(const char *path,item233 *o,unsigned min,unsigned max,unsigned char *data,unsigned prefix){
    FILINFO info; FIL f; UINT n=0;
    memset(o,0,sizeof *o);
    FRESULT result=f_stat(path,&info);
    if(result!=FR_OK){
        o->fr=result;
        return o->status=(result==FR_NO_PATH||result==FR_NO_FILE)?F_MISSING:F_STAT;
    }
    if(info.fattrib&AM_DIR)return o->status=F_DIR;
    o->bytes=info.fsize>0x7fffffffu?0x7fffffffu:(unsigned)info.fsize;
    if(info.fsize<min||info.fsize>max)return o->status=F_SIZE;
    result=f_open(&f,path,FA_READ);
    if(result!=FR_OK){o->fr=result;return o->status=F_OPEN;}
    unsigned length=prefix?prefix:o->bytes;
    result=f_read(&f,data,length,&n);
    FRESULT last=f_close(&f);
    if(result!=FR_OK){o->fr=result;return o->status=F_READ;}
    if(n!=length)return o->status=F_SHORT;
    if(last!=FR_OK){o->fr=last;return o->status=F_CLOSE;}
    return F_OK233;
}

static int marker233(const unsigned char *p,unsigned size,const char *match){
    unsigned len=strlen(match);
    for(unsigned n=0;n+len<=size;n++)
        if(*match==p[n]&&!memcmp(p+n,match,len))return 1;
    return 0;
}
static unsigned char nv233[0x8000];
static unsigned pair233(unsigned pair,unsigned char *fw,unsigned char *nv){
    item233 *a=r233.file[pair],*b=a+1;
    if(!file233(paths233[pair][0],a,0x20000,0x100000,fw,0)){
        if(!marker233(fw,1024,"DBPP")||!marker233(fw,a->bytes,"4356a3-roml"))
            a->status=F_FORMAT;
    }
    if(!file233(paths233[pair][1],b,64,sizeof nv233,nv233,0)){
        if(memcmp(nv233,"NVRAMRev=",9))b->status=F_FORMAT;
        else {
            r233.packed=wlanfw_nvram_binary(nv233,b->bytes,nv,0x10000);
            if(!r233.packed)b->status=F_PACK;
        }
    }
    memset(nv233,0,sizeof nv233);
    if(!a->status&&!b->status){r233.chosen=pair+1;return 0;}
    if(a->status==F_MISSING&&b->status==F_MISSING)return 10;
    for(unsigned i=0;i<2;i++){
        unsigned e=a[i].status;
        if(e==F_DIR)return 16;
        if(e==F_SIZE)return 13;
        if(e==F_FORMAT)return 14;
        if(e==F_PACK)return 15;
        if(e!=F_MISSING&&e!=F_OK233)return 12;
    }
    return 11;
}
static void begin233(unsigned type){
    memset(&r233,0,sizeof r233);
    r233.hw=type<4?type:4;
    r233.radio=99;
    r233.cache=99;
    r233.gui.status=F_SKIP;
    for(unsigned i=0;i<2;i++)for(unsigned j=0;j<2;j++)r233.file[i][j].status=F_SKIP;
    log_name233[0]=0;
}
static void cache233(unsigned char *fw,unsigned char *nv){
    unsigned head[7]={0};
    if(!file233("nxboot/gui.bin",&r233.gui,sizeof head,0x700000,(unsigned char*)head,sizeof head)){
        if(head[1]!=0x55475748u||head[3]!=NYX_LOAD_ADDR||head[2]!=head[3]+r233.gui.bytes)
            r233.gui.status=F_FORMAT;
        else if(head[4]==0x3431584eu&&head[5]==0x3332584eu&&!(head[6]&255))
            r233.gui_version=head[6];
    }
    unsigned primary=pair233(0,fw,nv);
    if(!primary){r233.cache=0;return;}
    unsigned legacy=pair233(1,fw,nv);
    r233.cache=legacy==0?0:(primary==10?legacy:primary);
    if(!r233.chosen)r233.packed=0;
}

/* Do not touch an existing file, even if a previous check was interrupted. */
static unsigned write233(const char *path,const void *data,unsigned len,int temporary,unsigned *detail){
    FIL f; UINT n=0;
    FRESULT fr=f_open(&f,path,FA_WRITE|FA_CREATE_NEW);
    *detail=fr;
    if(fr!=FR_OK)return fr==FR_EXIST?29:21;
    unsigned code=0;
    fr=f_write(&f,data,len,&n);
    if(fr!=FR_OK||n!=len)code=22;
    FRESULT end=f_close(&f);
    if(!code&&end!=FR_OK){code=23;fr=end;}
    if(!code){
        item233 check;
        if(file233(path,&check,len,len,rx233,0)){code=24;fr=check.fr;}
        else if(memcmp(data,rx233,len))code=25;
    }
    if(temporary||code){
        FRESULT rm=f_unlink(path);
        if(rm!=FR_OK){code=26;fr=rm;}
    }
    *detail=fr;
    return code;
}
static void check_sd233(void){
    for(unsigned n=0;n<sizeof tx233;n++)tx233[n]=(unsigned char)((n*37)^(n>>4));
    for(unsigned i=0;i<3;i++){
        r233.sd=write233(temps233[i],tx233,sizeof tx233,1,&r233.fr);
        if(r233.sd!=29)return;
    }
}
/* Fixed vocabulary plus numbers only. No raw file text, console dumps,
 * identifiers, credentials, network names or addresses. */
static unsigned report_text233(void){
    char *p=log_buf233;
    s_printf(p,"NX Boot 0.23.3 Wi-Fi\r\nbuild=0.23.3-R4\r\ncommit=" NXBOOT_REVISION "\r\nloader_log=mask-only\r\nloader_detail=split-512\r\nmodel=%s\r\nsd=D%02d fr=%d\r\ngui_header=%s fr=%d bytes=%d\r\n",
        model233[r233.hw],r233.sd,r233.fr,states[r233.gui.status],r233.gui.fr,r233.gui.bytes);
    p+=strlen(p);
    if(r233.gui_version){
        s_printf(p,"gui_version=%d.%d.%d\r\n",r233.gui_version>>24,(r233.gui_version>>16)&255,(r233.gui_version>>8)&255);
        p+=strlen(p);
    }
    for(unsigned i=0;i<2;i++)for(unsigned j=0;j<2;j++){
        item233 *f=&r233.file[i][j];
        s_printf(p,"%s=%s fr=%d bytes=%d\r\n",paths233[i][j],states[f->status],f->fr,f->bytes);
        p+=strlen(p);
    }
    s_printf(p,"cache=C%02d source=%s\r\n",r233.cache,source233[r233.chosen]);
    p+=strlen(p);
    if(wifi_cache_warning23[0]){
        s_printf(p,"cache_warning=%s\r\n",wifi_cache_warning23);
        p+=strlen(p);
    }
    if(r233.radio==99)strcpy(p,"radio=R99 not_run\r\n");
    else s_printf(p,"radio=R%02d stage=%d result=%d networks=%d elapsed_ms=%d\r\n",
                  r233.radio,r233.step,r233.rc,r233.aps,r233.ms);
    p+=strlen(p);
    const wifi_issue23_t *e=&wifi_issue23;
    if(e->code){
        if(wifi_file_stage23(e->code)){
            wifi_io23_t io=e->io;
            s_printf(p,"foreground=W%02d driver=not_started elapsed_ms=%d\r\n"
                     "emmc_ready=%d init_fail_delta=%d rw_fail_delta=%d\r\n"
                     "sd_ready=%d init_fail_delta=%d rw_fail_delta=%d\r\n"
                     "shared_retry_delta=%d\r\nstorage_note=%s\r\n",
                     e->code,e->elapsed,io.emmc_ready,io.emmc_init,io.emmc_rw,
                     io.sd_ready,io.sd_init,io.sd_rw,io.retries,wifi_io_status23(io));
        }else s_printf(p,"foreground=W%02d stage=%d result=%d elapsed_ms=%d\r\n",
                       e->code,e->step,e->result,e->elapsed);
        p+=strlen(p);
        if(e->loader_rc){
            s_printf(p,"loader_rc=%s%d\r\nloader_error=%s\r\n",e->loader_rc<0?"-":"",
                     e->loader_rc<0?0u-(unsigned)e->loader_rc:(unsigned)e->loader_rc,e->loader_error);
            p+=strlen(p);
        }
        if(e->code==WD_RESOURCE){
            const wifi_detail23_t *d=public_detail23(e->resource.detail);
            s_printf(p,"detail_code=%s\r\nlast_public_phase=%s\r\nstop=%d/7\r\nphase=%s\r\nreason=%s\r\n",
                     d->code,progress_label23(e->resource.progress),wifi_row23(e->code,e->step)+1,d->phase,d->reason);
        }else s_printf(p,"stop=%d/7\r\nphase=%s\r\nreason=%s\r\n",wifi_row23(e->code,e->step)+1,
                     wifi_phase23(e->code,e->step),wifi_reason23(e->code));
    }else strcpy(p,"foreground=none\r\n");
    if(r233.radio>=34 && r233.radio<=41){
        p+=strlen(p);
        unsigned code=wifi_driver_issue23(r233.rc);
        s_printf(p,"scan_phase=%s\r\n",wifi_step23(r233.step));
        if(code)s_printf(p+strlen(p),"scan_issue=W%02d %s\r\n",code,wifi_reason23(code));
    }
    return strlen(log_buf233);
}
static unsigned log233(unsigned *detail){
    unsigned len=report_text233();
    log_name233[0]=0;
    *detail=0;
    if(!r233.card)return 20;
    for(;free_index233<=999;){
        char path[40];
        s_printf(path,"nxboot/d233-%03d.txt",free_index233++);
        unsigned c=write233(path,log_buf233,len,0,detail);
        if(c==29)continue;
        if(!c)strcpy(log_name233,path);
        return c;
    }
    return 29;
}
