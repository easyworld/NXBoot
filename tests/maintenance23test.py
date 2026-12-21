"""Run the device's repair and cleanup code on isolated, synthetic FatFs files.

No SD card, console, Wi-Fi profile or signing key is used. Test doubles below
only model the success/failure contract of catalog and file verification.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run


HARNESS = r'''
#include <assert.h>
#include <errno.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define MAINTENANCE_TEST23
#define s_printf sprintf
typedef unsigned char u8;
typedef uint32_t u32;
typedef unsigned UINT;
typedef FILE *FIL;
typedef struct {size_t fsize;int fattrib;} FILINFO;
typedef int FRESULT;
enum {FR_OK,FR_NO_FILE,FR_NO_PATH,FR_ERR,FA_WRITE=4,FA_CREATE_NEW=8,
      AM_RDO=1,AM_DIR=2,AM_SYS=4,AM_HID=8};
static int g_sd_ok=1,recovery,cut_after;
static jmp_buf reboot;
static int sd_mount(void){return 0;}
static unsigned get_tmr_us(void){static unsigned now;return now+=20;}
static int f_stat(const char*p,FILINFO*i){
    struct stat s;
    if(stat(p,&s))return errno==ENOENT?FR_NO_FILE:FR_ERR;
    i->fsize=s.st_size;
    i->fattrib=S_ISDIR(s.st_mode)?AM_DIR:(s.st_mode&0200)?0:AM_RDO;
    return FR_OK;
}
static int state14(const char*p){
    FILINFO i;int r=f_stat(p,&i);
    return r==FR_NO_FILE?0:r==FR_OK&&!(i.fattrib&AM_DIR)?1:-1;
}
static int read_at(const char*p,unsigned off,void*b,unsigned n){
    FILE*f=fopen(p,"rb");if(!f)return 0;
    int ok=!fseek(f,off,SEEK_SET)&&fread(b,1,n,f)==n;
    return !fclose(f)&&ok;
}
static int f_open(FIL*f,const char*p,unsigned mode){
    assert(mode==(FA_WRITE|FA_CREATE_NEW));*f=fopen(p,"wbx");
    return *f?FR_OK:FR_ERR;
}
static int f_write(FIL*f,const void*b,UINT size,UINT*n){
    *n=fwrite(b,1,size,*f);return *n==size?FR_OK:FR_ERR;
}
static int f_close(FIL*f){return fclose(*f);}
static int f_unlink(const char*p){return unlink(p);}
static int f_rename(const char*from,const char*to){
    if(state14(to)||rename(from,to))return FR_ERR;
    if(cut_after&&!--cut_after)longjmp(reboot,1);
    return FR_OK;
}
static unsigned crc32_calc(unsigned crc,const u8*buf,unsigned n){
    for(unsigned i=0;i<n;i++)crc=crc*33+buf[i];
    return crc;
}
static unsigned installed11(unsigned i){return i==0?0x01020300:0;}
static unsigned get32le(const u8*b){unsigned v;memcpy(&v,b,4);return v;}
static unsigned valid10(const u8*b,unsigned n){return n==1080&&b[0]==1;}
static int se_sha_hash_256_oneshot(u8*dst,const u8*b,unsigned n){
    assert(n==32);memcpy(dst,b,32);return 0;
}
#include "repair23.h"
#include "maintenance23.h"

static const char orig[]="# personal\r\n[config]\r\nautoboot=1\r\n[Existing]\npayload=bootloader/payloads/other.bin";
static char data[IPL_MAX23+385];
static void put(const char*p,const void*b,size_t n){
    FILE*f=fopen(p,"wb");assert(f&&fwrite(b,1,n,f)==n&&!fclose(f));
}
static void enter(const char*name){
    assert(!mkdir(name,0700)&&!chdir(name));
    assert(!mkdir("nxboot",0700)&&!mkdir("bootloader",0700));
}
static void test_append(void){
    const char *bad[]={"","[my boot]","[config]\n[config]","[config]\n[bad",
        "[config]\n[NX Boot - Stock]\n","[config]\nautoboot=3\n[One]\n",
        "[config]\nautoboot=foo","[config]\nautoboot=0\nautoboot=1\n"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)
        assert(!append_safe23(bad[i],strlen(bad[i]),7));
    assert(!append_safe23("[config]\0x",10,7));
    assert(!append_safe23(orig,IPL_MAX23+1,7));
    for(unsigned i=1;i<8;i++){
        strcpy(data,orig);
        assert(compose23(data,strlen(orig),i)>strlen(orig));
        assert(!memcmp(data,orig,strlen(orig)));
        for(unsigned j=0;j<3;j++)assert(!!strstr(data,titles23[j])==!!(i&(1u<<j)));
        if(i&2)assert(strstr(data,"emummcforce=1\n"));
        if(i&4)assert(strstr(data,"stock=1\nemummc_force_disable=1\n"));
    }
    puts("PASS repair templates and unsupported configuration guards");
}
static void interrupted(int phase){
    char name[20];sprintf(name,"cut%d",phase);enter(name);
    put(IPL23,orig,strlen(orig));RepairRecord23 p;
    assert(plan_repair23(&p,7,data));cut_after=phase;
    if(!setjmp(reboot)){
        apply_repair23(&p,7,data);assert(0);
    }
    assert(repair_recover23()==1&&repair_recover23()==0);
    if(phase==3){
        assert(repair_match23(IPL23,p.newlen,p.newcrc));
        assert(repair_match23("nxboot/ipl23-0.bak",p.oldlen,p.oldcrc));
    }else assert(repair_match23(IPL23,p.oldlen,p.oldcrc));
    assert(!chdir(".."));
}
static void test_commit(void){
    for(int i=1;i<=3;i++)interrupted(i);
    puts("PASS simulated restart after each of three file renames");
    enter("commit");
    RepairRecord23 p;
    put("nxboot/ipl23-0.bak","user",4);
    put(IPL23,orig,strlen(orig));
    assert(plan_repair23(&p,7,data)&&p.slot==1);
    put(IPL23,"[config]\n",9);
    assert(!apply_repair23(&p,7,data));
    assert(!state14("nxboot/ipl23-1.bak"));
    put(IPL23,orig,strlen(orig));
    assert(apply_repair23(&p,7,data));
    assert(repair_match23(IPL23,p.newlen,p.newcrc));
    assert(repair_match23("nxboot/ipl23-1.bak",p.oldlen,p.oldcrc));
    assert(repair_match23("nxboot/ipl23-0.bak",4,crc32_calc(0,(const u8*)"user",4)));
    assert(!chdir(".."));enter("blank");
    assert(plan_repair23(&p,5,data)&&!p.oldlen);
    assert(apply_repair23(&p,5,data)&&strstr(data,"[config]\nautoboot=0\n"));
    assert(!state14("nxboot/ipl23-0.bak")&&!state14(REPAIR_TXN23));
    put(REPAIR_TXN23,"bad",3);
    assert(repair_recover23()<0&&repair_match23(IPL23,p.newlen,p.newcrc));
    assert(!chdir(".."));
    puts("PASS changed preview, existing backup, new file, damaged marker");
}
static void test_cache(void){
    enter("cleanup");
    const char *protected[]={"nxboot/restore7.dat","nxboot/config.ini","nxboot/gui.bin",
        "nxboot/ipl23-3.bak","nxboot/other.zip","nxboot/unrelated.part"};
    for(unsigned i=0;i<sizeof protected/sizeof *protected;i++)put(protected[i],"keep",4);
    u8 header[95]="NXWIFI7";header[8]=1;
    put(parts23[0],header,sizeof header);put(parts23[1],"invalid",7);
    header[63]=1;put(parts23[2],header,sizeof header);
    CacheSet23 s;partials23(&s);assert(s.count==1&&s.total==95);
    header[63]=0;header[8]=2;put(parts23[0],header,sizeof header);
    assert(!clear_set23(&s,1));partials23(&s);
    recovery=-1;assert(!clear_set23(&s,1));recovery=0;
    assert(clear_set23(&s,1)&&!state14(parts23[0]));
    assert(state14(parts23[1])&&state14(parts23[2]));
    const char *zip="nxboot/ams-1.2.3.zip";
    u8 catalog[1080]={0};catalog[17]=3;catalog[18]=2;catalog[19]=1;catalog[20]=32;
    memset(catalog+24,42,32);
    put(zip,catalog+24,32);put(cache_keys23[0],catalog,sizeof catalog);
    packages23(&s);assert(!s.count);
    catalog[0]=1;put(cache_keys23[0],catalog,sizeof catalog);
    packages23(&s);assert(s.count==1&&s.total==32);
    put(zip,catalog,32);assert(!clear_set23(&s,0)&&state14(zip));
    put(zip,catalog+24,32);assert(clear_set23(&s,0)&&!state14(zip));
    for(unsigned i=0;i<sizeof protected/sizeof *protected;i++)
        assert(repair_match23(protected[i],4,crc32_calc(0,(const u8*)"keep",4)));
    unsigned wr=0,rd=0;
    assert(probe_storage23(&wr,&rd)&&wr&&rd&&!state14(PROBE_PATH23));
    put(PROBE_PATH23,"mine",4);
    assert(!probe_storage23(&wr,&rd));
    assert(repair_match23(PROBE_PATH23,4,crc32_calc(0,(const u8*)"mine",4)));
    puts("PASS file round trip preserves existing temporary name");
    assert(!chdir(".."));
    puts("PASS cache whitelist, change detection, signature and digest rejection, protected files");
}
int main(void){
    test_append();test_commit();test_cache();
    return 0;
}
'''


if __name__ == '__main__':
    gui = Path(__file__).resolve().parents[1] / 'hw' / 'gui'
    with TemporaryDirectory() as tmp:
        Path(tmp, 'maintenance.c').write_text(HARNESS)
        run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',
             '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I', str(gui),
             'maintenance.c', '-o', 'maintenance'], check=True, cwd=tmp)
        run(['./maintenance'], check=True, cwd=tmp)
