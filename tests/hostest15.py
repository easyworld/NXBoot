"""Exercise NX Boot 0.15 HOS detection on synthetic storage, with and without an optional trusted provider.

Run with Python 3 in the unpacked source root. Requires GCC and a POSIX test host.
All generated files and emulated devices are isolated under a temporary directory.
Only the public, unencrypted release manifest supplies the test compatibility rules.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import struct
import subprocess


def section(source, start, stop):
    left = source.index(start)
    return source[left:source.index(stop, left)]


def number(version):
    major, minor, patch = map(int, version.split('.'))
    return major << 24 | minor << 16 | patch << 8


def fixture(manifest):
    """Encode the read-only rows consumed by range9 and support15, without any external storage."""
    builds = manifest["builds"]
    components = manifest["components"]
    rows = bytearray(struct.pack('<4sIII', b'SIM0', manifest["revision"], len(builds), len(components)))
    for date, lo, hi in builds:
        rows.extend(struct.pack('<8sII', date.encode('ascii'), number(lo), number(hi)))
    for name, ver, lo, hi in components:
        rows.extend(struct.pack('<4I', {"Atmosphere": 0, "Hekate": 1}[name], number(ver), number(lo), number(hi)))
    return 'static unsigned char active9[]={' + ','.join(map(str, rows)) + '};\n'


def make_sd(root):
    def add(path, data=b''):
        p = root / 'emuMMC' / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        return p

    def raw(target, base):
        add(target + '/raw_based', struct.pack('<I', base))

    def file_based(target, date, field=16, size=512, has_file=True):
        add(target + '/file_based')
        if size:
            add(target + '/eMMC/00', bytes(size))
        if has_file:
            with add(target + '/eMMC/BOOT0').open('wb') as f:
                data = bytearray(512)
                data[field:field+8] = date
                f.seek(0x100000)
                f.write(data)

    raw('RAW2', 0xa000)
    raw('RAW1', 0x2000)
    file_based('SD01', b'20161121', 0x180)
    file_based('SD00', b'20251009')
    file_based('SD02', b'20991231')
    file_based('MISSING', b'20251009', has_file=False)
    file_based('SHORT', b'20251009', size=511)
    file_based('NODATA', b'20251009', size=0)
    file_based('DOUBLE', b'20251009')
    raw('DOUBLE', 0xb000)
    raw('BEYOND', 0x200000 - 0x800)
    raw('NULLRAW', 0)
    add('TRUNC/raw_based', b'\x01\x02')
    raw('BROKEN', 0xc000)
    add('not-a-target/placeholder')
    add('emummc.ini', b'[emummc]\nenabled=1\nsector=0\npath=emuMMC/SD00\n')


STUBS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdbool.h>
#define ARRAY_SIZE(x) (sizeof(x)/sizeof((x)[0]))
#define s_printf sprintf
#define V(a,b,c) (((unsigned)(a)<<24)|((unsigned)(b)<<16)|((unsigned)(c)<<8))
typedef uint32_t u32;
typedef uint8_t u8;
typedef unsigned UINT;
typedef FILE* FIL;
typedef int FRESULT;
typedef struct {long fsize;int fattrib;char fname[256];} FILINFO;
enum {FR_OK=0,FR_NO_FILE=1,FR_NO_PATH=2,AM_DIR=4,FA_READ=16};
static int f_stat(const char* path,FILINFO* info){
 struct stat s;
 if(stat(path,&s))return errno==ENOENT?FR_NO_FILE:8;
 info->fsize=s.st_size;
 info->fattrib=S_ISDIR(s.st_mode)?AM_DIR:0;
 return FR_OK;
}
static int f_open(FIL*f,const char*p,int mode){
 assert(mode==FA_READ);*f=fopen(p,"rb");return *f?FR_OK:FR_NO_FILE;
}
static int f_close(FIL*f){return fclose(*f);}
static int f_lseek(FIL*f,u32 off){return fseek(*f,off,SEEK_SET);}
static int f_read(FIL*f,void*b,unsigned n,UINT*got){*got=fread(b,1,n,*f);return ferror(*f);}
typedef struct {DIR* d;} MockDir;
#define DIR MockDir
static int f_opendir(DIR* d,const char*p){
 assert(!strcmp(p,"emuMMC"));d->d=opendir(p);return d->d?FR_OK:FR_NO_PATH;
}
static const char **forced_order;
static int f_readdir(DIR* d,FILINFO* info){
 const char*name;
 if(forced_order)name=*forced_order++;
 else {struct dirent*e=readdir(d->d);name=e?e->d_name:NULL;}
 if(!name){info->fname[0]=0;return FR_OK;}
 assert(strlen(name)<sizeof info->fname);
 strcpy(info->fname,name);
 char path[320];snprintf(path,sizeof path,"emuMMC/%s",info->fname);
 return f_stat(path,info);
}
static int f_closedir(DIR*d){return closedir(d->d);}
static int g_emmc_ok=1,sys_error,raw_error;
static unsigned partition;
typedef struct {unsigned sec_cnt;} Device;
static Device emmc_storage={.sec_cnt=0x200000},sd_storage={.sec_cnt=0x200000};
static int sdmmc_storage_set_mmc_partition(Device*dev,unsigned p){
 assert(dev==&emmc_storage&&p<=1);partition=p;return 0;
}
static const char*sys_date="20260930";
static int sdmmc_storage_read(Device*dev,unsigned block,unsigned count,void*out){
 const char*date=NULL;unsigned field=16;
 assert(count==1);
 if(dev==&emmc_storage){
  assert(partition==1&&block==0x800);
  if(sys_error)return 1;
  date=sys_date;
 }else{
  assert(dev==&sd_storage);
  if(block==0x2800){
   if(raw_error)return 1;
   date="20260123";field=0x180;
  }else if(block==0xa800)date="20260730";
  else if(block==0xc800)return 1;
  else assert(0 && "invalid or ambiguous sector access");
 }
 memset(out,0,512);memcpy((u8*)out+field,date,8);return 0;
}
'''

TESTS = r'''
#ifdef TEST_PROVIDER
static int enabled=0, provider_error=0;
static unsigned version_raw=V(22,1,0);
int trusted_hos15(unsigned media,const char*path,unsigned base,unsigned*out){
 if(!enabled)return 0;
 if(media==MEDIA_SYS){
  assert(!strcmp(path,"sysMMC")&&base==0);
  *out=V(23,5,0);return 1;
 }
 if(!strcmp(path,"emuMMC/RAW1")){
  assert(media==MEDIA_RAW&&base==0x2000);
  *out=version_raw;return 1;
 }
 if(!strcmp(path,"emuMMC/SD00")){
  assert(media==MEDIA_FILE&&base==0);
  *out=V(21,1,0);return provider_error?-1:1;
 }
 if(!strcmp(path,"emuMMC/RAW2")){
  assert(media==MEDIA_RAW&&base==0xa000);
  *out=V(22,1,0);return 0;
 }
 return 0;
}
#endif
static void check(const Hos15*h,unsigned accuracy,unsigned lo,unsigned hi){
 if(h->accuracy!=accuracy||h->lo!=lo||h->hi!=hi){
  fprintf(stderr,"got (%u,%08x,%08x), expected (%u,%08x,%08x)\n",
    h->accuracy,h->lo,h->hi,accuracy,lo,hi);
  abort();
 }
}
static Target* find_target(const char*path){
 for(unsigned i=0;i<nt;i++)if(!strcmp(targets[i].path,path))return targets+i;
 fprintf(stderr,"missing target %s\n",path);abort();
}
static void unknown(const Hos15*h){check(h,HOS_UNKNOWN,0,0);}
static void estimates(void){
 assert(sysver(&real15));assert(partition==0);
 check(&real15,HOS_ESTIMATE,V(23,5,0),V(23,6,0));
 enumerate9();assert(nt==13);
 Target*a=find_target("emuMMC/RAW1"),*b=find_target("emuMMC/RAW2");
 Target*c=find_target("emuMMC/SD00"),*d=find_target("emuMMC/SD01");
 assert(a->base==0x2000&&b->base==0xa000&&a->media==MEDIA_RAW&&b->media==MEDIA_RAW);
 assert(c->base==0&&d->base==0&&c->media==MEDIA_FILE&&d->media==MEDIA_FILE);
 check(&a->hos,HOS_ESTIMATE,V(22,0,0),V(22,5,0));
 check(&b->hos,HOS_ESTIMATE,V(23,0,0),V(23,0,1));
 check(&c->hos,HOS_ESTIMATE,V(21,0,0),V(21,2,0));
 check(&d->hos,HOS_ESTIMATE,V(1,0,0),V(1,0,0));
 unknown(&find_target("emuMMC/SD02")->hos);
 puts("PASS independent sysMMC, RAW1, RAW2, SD00, SD01 and unrecognized date; singleton remains estimated");
 const char*bad[]={"MISSING","SHORT","NODATA","DOUBLE","BEYOND","NULLRAW","TRUNC","BROKEN"};
 for(unsigned i=0;i<ARRAY_SIZE(bad);i++){
  char name[48];snprintf(name,sizeof name,"emuMMC/%s",bad[i]);unknown(&find_target(name)->hos);
 }
 puts("PASS missing BOOT0, missing/truncated 00, conflicting markers, invalid sectors, short marker and raw I/O failure");
 sys_error=1;assert(!sysver(&real15));assert(partition==0);unknown(&real15);
 sys_error=0;sys_date="20991231";assert(!sysver(&real15));unknown(&real15);
 sys_date="20260930";assert(sysver(&real15));
 g_emmc_ok=0;assert(!sysver(&real15));unknown(&real15);g_emmc_ok=1;
 raw_error=1;assert(!target_read(a));unknown(&a->hos);
 check(&b->hos,HOS_ESTIMATE,V(23,0,0),V(23,0,1));
 raw_error=0;assert(target_read(a));check(&a->hos,HOS_ESTIMATE,V(22,0,0),V(22,5,0));
 assert(!rename("emuMMC/SD00/eMMC/BOOT0","emuMMC/SD00/eMMC/BOOT0.old"));
 assert(!target_read(c));unknown(&c->hos);
 assert(!rename("emuMMC/SD00/eMMC/BOOT0.old","emuMMC/SD00/eMMC/BOOT0"));
 assert(target_read(c));check(&c->hos,HOS_ESTIMATE,V(21,0,0),V(21,2,0));
 puts("PASS re-reading after transient failures clears stale values without affecting other targets");
}
static void support_tests(void){
 unsigned lo=V(23,5,0),hi=V(23,6,0),ams=V(1,12,3),hk=V(6,5,6);
 assert(support15(0,ams,lo,hi,hi)==1);
 assert(support15(1,hk,lo,hi,0)==1);
 assert(support15(0,V(1,12,2),lo,hi,hi)==0);
 assert(support15(0,V(1,12,2),lo,lo,hi)==1);
 assert(support15(0,V(1,12,2),hi,hi,hi)==-1);
 assert(support15(0,ams,lo,hi,lo)==0);
 assert(support15(0,ams,lo,hi,V(22,0,0))==-1);
 assert(support15(1,V(5,6,4),V(13,0,0),V(13,2,0),0)==0);
 assert(support15(1,V(5,6,4),V(13,0,0),V(13,0,0),0)==1);
 assert(support15(1,V(5,6,4),V(13,1,0),V(13,1,0),0)==-1);
 assert(support15(0,ams,0,0,hi)==0);
 assert(support15(1,hk,hi,lo,0)!=1);
 assert(support15(1,0,lo,hi,0)==0);
 assert(support15(0,V(9,9,9),lo,hi,hi)==0);
 assert(support15(0,ams,V(21,1,0),V(21,1,0),hi)==1);
 puts("PASS component coverage, exact inner patch, package cap, incomplete range, unrelated version and unknown targets");
}
static void launch_guard(void){
 char line[80];
 assert(sysver(&real15));
 enumerate9();
 config13=2;slot[1]=1;slot[3]=3;
 for(unsigned i=0;i<nt;i++)targets[i].index=2;
 Target*one=find_target("emuMMC/SD01"),*other=find_target("emuMMC/SD00");
 Target*bad=find_target("emuMMC/SD02");
 hos_line15(line,&one->hos);assert(strstr(line,"1.0.0")&&strstr(line,"估算"));
 hos_line15(line,&real15);assert(strstr(line,"23.5.0")&&strstr(line,"23.6.0")&&strstr(line,"估算"));
 hos_line15(line,&bad->hos);assert(strstr(line,"未知"));
 ams=V(1,12,2);limit=V(23,6,0);hkver=V(6,5,6);
 assert(reason13(1,NULL)->help&&reason13(3,NULL)->help);
 assert(!reason13(2,one)->help&&!reason13(2,other)->help);
 assert(reason13(2,bad)->help&&reason13(2,find_target("emuMMC/MISSING"))->help);
 ams=V(1,12,3);
 assert(!reason13(1,NULL)->help&&!reason13(3,NULL)->help);
 component9=4;
 assert(install_ok9(0,ams,limit));
 assert(!install_ok9(0,V(1,12,2),limit));
 assert(!install_ok9(1,V(5,6,4),0));
 component9=0;
 assert(install_ok9(0,V(1,12,2),limit));
 assert(!install_ok9(0,V(9,9,9),limit));
 hkver=V(5,6,4);
 assert(!reason13(2,one)->help&&reason13(2,other)->help);
 assert(reason13(1,NULL)->help&&reason13(3,NULL)->help);
 puts("PASS HOS labels, sysMMC/stock shared guard, per-emuMMC eligibility and automatic update regression guard");
}

#ifdef TEST_PROVIDER
static void exact(void){
 enabled=1;sys_error=1;raw_error=1;
 assert(!rename("emuMMC/SD00/eMMC/BOOT0","emuMMC/SD00/eMMC/BOOT0.old"));
 assert(sysver(&real15));assert(partition==0);
 check(&real15,HOS_EXACT,V(23,5,0),V(23,5,0));
 char line[80];hos_line15(line,&real15);
 assert(strstr(line,"23.5.0")&&strstr(line,"精确")&&!strstr(line,"估算"));
 ams=V(1,12,2);limit=V(23,6,0);hkver=V(6,5,6);
 assert(!reason13(1,NULL)->help&&!reason13(3,NULL)->help);
 enumerate9();
 Target*a=find_target("emuMMC/RAW1"),*b=find_target("emuMMC/RAW2");
 Target*c=find_target("emuMMC/SD00"),*d=find_target("emuMMC/SD01");
 check(&a->hos,HOS_EXACT,V(22,1,0),V(22,1,0));
 check(&b->hos,HOS_ESTIMATE,V(23,0,0),V(23,0,1));
 check(&c->hos,HOS_EXACT,V(21,1,0),V(21,1,0));
 check(&d->hos,HOS_ESTIMATE,V(1,0,0),V(1,0,0));
 unknown(&find_target("emuMMC/SD02")->hos);
 puts("PASS trusted per-target values without BOOT0 reads, independent fallback on other systems");
 assert(!rename("emuMMC/SD00/eMMC/BOOT0.old","emuMMC/SD00/eMMC/BOOT0"));
 sys_error=raw_error=0;
 Hos15 previous=a->hos;
 assert(target_read(a)&&same15(&previous,&a->hos));
 provider_error=1;assert(target_read(c));
 check(&c->hos,HOS_ESTIMATE,V(21,0,0),V(21,2,0));
 provider_error=0;
 unsigned invalid[]={0,V(0,1,0),V(255,0,0),V(22,1,0)|1u};
 for(unsigned i=0;i<ARRAY_SIZE(invalid);i++){
  version_raw=invalid[i];
  assert(target_read(a));
  check(&a->hos,HOS_ESTIMATE,V(22,0,0),V(22,5,0));
  assert(!same15(&previous,&a->hos));
 }
 version_raw=V(22,1,0);
 enabled=0;assert(sysver(&real15));
 check(&real15,HOS_ESTIMATE,V(23,5,0),V(23,6,0));
 assert(target_read(c));check(&c->hos,HOS_ESTIMATE,V(21,0,0),V(21,2,0));
 puts("PASS absent, malformed and failing provider replies revert to local BOOT0 without retaining exact status");
}
#endif
static void duplicates(void){
 assert(!mkdir("emuMMC/RAW3",0700));
 assert(!link("emuMMC/RAW1/raw_based","emuMMC/RAW3/raw_based"));
 enumerate9();
 unknown(&find_target("emuMMC/RAW1")->hos);
 unknown(&find_target("emuMMC/RAW3")->hos);
 check(&find_target("emuMMC/RAW2")->hos,HOS_ESTIMATE,V(23,0,0),V(23,0,1));
 /* Expose the previously order-dependent missed pair during sorting. */
 const char *order[]={"RAW2","RAW3","RAW1",NULL};
 forced_order=order;enumerate9();forced_order=NULL;
 assert(nt==3);
 unknown(&find_target("emuMMC/RAW1")->hos);
 unknown(&find_target("emuMMC/RAW3")->hos);
 check(&find_target("emuMMC/RAW2")->hos,HOS_ESTIMATE,V(23,0,0),V(23,0,1));
 assert(!unlink("emuMMC/RAW3/raw_based"));assert(!rmdir("emuMMC/RAW3"));
 puts("PASS duplicate RAW base never accepted; unrelated RAW remains readable");
}
int main(void){
 estimates();support_tests();duplicates();launch_guard();
#ifdef TEST_PROVIDER
 exact();
#endif
 return 0;
}
'''


def main():
    root = Path.cwd()
    gui = root / 'hw/gui'
    launcher = (gui / 'launcher.c').read_text()
    db = (gui / 'db9.c').read_text()
    manifest = json.loads((root / 'database/manifest.json').read_text())
    source = '\n'.join([
        STUBS,
        fixture(manifest),
        section(db, 'static unsigned get9(', 'unsigned revision9('),
        section(db, 'unsigned range9(', 'static const char *cats10'),
        section(launcher, 'static const char *hk[]', 'static lv_obj_t *msg'),
        section(launcher, 'static unsigned get32le(', 'static int package('),
        section(launcher, 'static u8 sector[512]', 'static int unique9('),
        'static int recovery;static unsigned config13,slot[5],component9,limit,ams;',
        section(launcher, 'static const char*stat9(', 'static void scan_extra('),
        section(launcher, 'typedef struct { const char *label,*help;', 'static lv_res_t dismiss13('),
        TESTS,
    ])
    with TemporaryDirectory(prefix='hos15-') as tmp:
        work = Path(tmp)
        (work / 'verify.c').write_text(source, encoding='utf-8')
        for linked in (False, True):
            variant = 'optional-provider' if linked else 'stock'
            print('\nHOS target test:', variant, flush=True)
            card = work / variant
            card.mkdir()
            make_sd(card)
            flags = ['-DTEST_PROVIDER'] if linked else []
            exe = work / ('test-' + variant)
            subprocess.run(['gcc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                            '-Wno-unused-function', '-Wno-unused-variable',
                            '-Werror=implicit-function-declaration', '-fsanitize=undefined',
                            '-fno-sanitize-recover=undefined', *flags, 'verify.c', '-o', exe],
                           cwd=work, check=True)
            subprocess.run([exe], cwd=card, check=True)


if __name__ == '__main__':
    main()
