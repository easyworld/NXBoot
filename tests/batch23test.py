"""Synthetic SD test for the real batch installer and its three journals.

Run from the repository root on Linux. No device or network required.
Only the network and board boundary is stubbed. The ZIP inflater, component
allowlists, DB signature check, backup, commit and undo paths are production C.
"""
import re
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path


SIM = r"""
#pragma once
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
typedef uint32_t u32, UINT, DWORD;
typedef uint8_t u8;
typedef int FRESULT;
typedef FILE *FIL;
typedef struct {unsigned long fsize;unsigned fattrib;} FILINFO;
typedef struct {unsigned csize;} FATFS;
#define FF_MIN_SS 512
#define s_printf sprintf
#define SHOW(x) ((void)0)
enum {FR_OK,FR_NO_FILE,FR_NO_PATH,FR_EXIST,FR_ERROR,AM_DIR=8,FA_READ=16,
      FA_WRITE=32,FA_CREATE_NEW=64,FA_CREATE_ALWAYS=128};
extern unsigned edits,cut,fail_package,low,no_space;
static void modified(void){if(++edits==cut)_Exit(73);}
static int f_stat(const char*p,FILINFO*b){
    struct stat s;
    if(stat(p,&s))return errno==ENOENT?FR_NO_FILE:FR_ERROR;
    b->fsize=s.st_size;b->fattrib=S_ISDIR(s.st_mode)?AM_DIR:0;return FR_OK;
}
static int f_open(FIL*f,const char*p,unsigned mode){
    *f=fopen(p,mode==FA_READ?"rb":mode&FA_CREATE_NEW?"wbx":"wb");
    return *f?FR_OK:errno==EEXIST?FR_EXIST:errno==ENOENT?FR_NO_FILE:FR_ERROR;
}
static long f_size(FIL *f){struct stat s;assert(!fstat(fileno(*f),&s));return s.st_size;}
static int f_read(FIL*f,void*b,UINT n,UINT*r){*r=fread(b,1,n,*f);return ferror(*f);}
static int f_write(FIL*f,const void*b,UINT n,UINT*r){*r=fwrite(b,1,n,*f);return ferror(*f);}
static int f_close(FIL*f){return fclose(*f);}
static int f_unlink(const char*p){
    if(unlink(p))return FR_ERROR;
    modified();return FR_OK;
}
static int f_rename(const char*p,const char*q){
    if(fail_package&&!strcmp(q,"atmosphere/package3")){
        fail_package=0;return FR_ERROR;
    }
    if(!access(q,F_OK)||rename(p,q))return FR_ERROR;
    modified();return FR_OK;
}
static int f_mkdir(const char*p){return !mkdir(p,0700)?FR_OK:errno==EEXIST?FR_EXIST:FR_ERROR;}
static int f_getfree(const char*p,DWORD*n,FATFS**f){
    static FATFS fs={64};*n=no_space?1:65536;*f=&fs;return FR_OK;
}
enum {MAX17050_RepSOC,BQ24193_ChargeStatus};
static int max17050_get_property(int p,int*n){*n=(low?7:85)*256;return 0;}
static int bq24193_get_property(int p,int*n){*n=0;return 0;}
"""
HEAD = r"""
#include "sim.h"
#include "db9.c"
unsigned edits,cut,low,no_space,fail_package;
int nx_recover(int),hk_recover(int),self_recover(int),batch_recover23(int);
int legacy_gui14(void){return 0;}
static int refresh12(void){
    if(batch_recover23(0)||nx_recover(0)||hk_recover(0)||self_recover(0))return 0;
    db_load9();
    /* Emulate a device with an older bundled revision. The incoming DB is
     * unmodified and verified with the real embedded publisher public key. */
    if(!preview23)memset(active9+4,0,4);
    return 1;
}
#define WIFI_ZIP_SLOT (8*1024*1024u)
static unsigned current_gui=0x00170000;
static struct {
    unsigned catlen,want12,done12;
    u8 catalog[5120];
    struct {unsigned installed,committed;}file12[3];
} mailbox,*W=&mailbox;
static u8 zipdata[3][256*1024];
static unsigned installed11(unsigned c){return c==3?current_gui:0x01000000;}
static void self_version12(unsigned v){current_gui=v;}
static int install_ok9(unsigned i,unsigned v,unsigned cap){return 1;}
static u8 *storage12(unsigned i){return zipdata[i];}
static int store12(unsigned i,u8*z,u32 n,u32 v,const u8 *sha){return 0;}
static void cp_clear(unsigned i){}
static void status7(const char*t){}
"""
MAIN = r"""
int main(int argc,char**argv){
    assert(argc==3);cut=atoi(argv[2]);
    const char*mode=argv[1];
    if(!strcmp(mode,"single")){
        db_load9();assert(batch_backup23());
        assert(self_recover(1)==1);assert(!batch_backup23());
        assert(batch_recover23(1)==-1);
        return 0;
    }
    if(!strcmp(mode,"recover")){
        assert(batch_recover23(0)>=0);
        assert(!nx_recover(0)&&!hk_recover(0)&&!self_recover(0));
        assert(!batch_recover23(0));return 0;
    }
    if(!strcmp(mode,"undo")||!strcmp(mode,"conflict")){
        db_load9();
        assert(batch_backup23());
        int ok=batch_recover23(1);
        assert(ok==(!strcmp(mode,"undo")?1:-1));
    }else{
        low=!strcmp(mode,"low");no_space=!strcmp(mode,"full");
        fail_package=!strcmp(mode,"fail");
        const u32 version[]={0x02000000,0x06080000,0x00180000};
        for(int i=0;i<3;i++){
            char name[24];sprintf(name,"../fixture%d.zip",i);
            int n=read23(name,zipdata[i],sizeof zipdata[i]);assert(n>0);
            memcpy(W->catalog+16+296*i,&version[i],4);
            memcpy(W->catalog+20+296*i,&n,4);
            W->file12[i].installed=installed11(ui12(i));W->file12[i].committed=n;
        }
        int n=read23("../compat.db",W->catalog+904,4096);
        assert(n>0);W->catlen=n+968;W->want12=W->done12=7;
        if(!strcmp(mode,"bad-db"))W->catalog[904+n-1]^=0x40;
        if(!strcmp(mode,"bad-zip"))zipdata[2][0]='X';
        const char *msg=save_batch12(1);
        if(failed12)fprintf(stderr,"%s\n",msg);
        assert(!failed12==!strcmp(mode,"install"));
        if(!failed12)assert(batch_backup23()&&current_gui==version[2]);
    }
    printf("%u\n",edits);return 0;
}
"""


def fixture(root, gui):
    base = root / 'base'
    old, new = {}, {}
    update = (gui / 'update7.c').read_text()
    paths = re.findall(r'static const char \*const dest7\[\]=\{([^}]+)\}', update)
    assert len(paths) == 2
    for i, files in enumerate([paths[1], paths[0], '"nxboot/gui.bin"']):
        with zipfile.ZipFile(root / f'fixture{i}.zip', 'w', compression=zipfile.ZIP_DEFLATED) as z:
            for j, name in enumerate(re.findall(r'"([^"]+)"', files)):
                buf = bytearray(b'new:' + name.encode())
                before = b'old:' + name.encode()
                if name == 'nxboot/gui.bin':
                    buf = bytearray(65536)
                    struct.pack_into('<III8sI', buf, 4, 0x55475748, 0x81010000, 0x81000000, b'NX14NX23', 0x00180000)
                    before = bytes(buf[:-1]) + b'x'
                    before = before[:24] + struct.pack('<I', 0x00170000) + before[28:]
                if name == 'bootloader/update.bin':
                    buf = bytearray(0x120)
                    buf[0x118:0x11f] = b'ICTC680'
                if name == 'atmosphere/package3':
                    buf = bytearray(96)
                    struct.pack_into('<I', buf, 4, 32)
                    struct.pack_into('<4sI12xII', buf, 32, b'FSS0', 96, 0x16000000, 0x02000000)
                z.writestr(name, buf)
                new[name] = bytes(buf)
                old[name] = before if j != 1 else None
    old['nxboot/cacheA.db'] = None
    new['nxboot/cacheA.db'] = (root / 'compat.db').read_bytes()
    for name in ['bootloader/hekate_ipl.ini', 'atmosphere/config/system_settings.ini', 'nxboot/config.ini']:
        old[name] = new[name] = b'preserve this user file'
    for name, data in old.items():
        if data:
            p = base / name
            p.parent.mkdir(exist_ok=True, parents=True)
            p.write_bytes(data)
    return base, old, new


def check(card, expected):
    for name, value in expected.items():
        p = card / name
        got = p.read_bytes() if p.exists() else None
        assert value == got, (card, name)
    assert not (card / 'nxboot/pending23.dat').exists()


def run(card, mode, index=0):
    result = subprocess.run(['../test', mode, str(index)], cwd=card, stdout=subprocess.PIPE)
    assert result.returncode == (73 if index else 0), (mode, index, result.returncode)
    return int(result.stdout or 0)


def main():
    gui = Path('hw/gui').resolve()
    code = (gui / 'gui_wifi.c').read_text()
    with tempfile.TemporaryDirectory(prefix='batch23-') as tmp:
        root = Path(tmp)
        (root / 'sim.h').write_text(SIM)
        prefix = code[code.index('static const char *const files12'):code.index('static const char *const checkpoints12')]
        batch = code[code.index('enum result12'):code.index('static void batch_result12')]
        (root / 'test.c').write_text(HEAD + prefix + batch + MAIN)
        units = ['update7','updatehk','updateself','miniz_tinfl','monocypher','monocypher-ed25519']
        subprocess.run(['gcc', '-DSIM', '-O1', '-fsanitize=undefined', '-fno-sanitize-recover=all',
                        '-I.', '-I', str(gui), 'test.c', *[str(gui / (x+'.c')) for x in units],
                        '-o', 'test'], cwd=root, check=True)
        shutil.copyfile('database/compat.db',root / 'compat.db')
        base, old, new = fixture(root, gui)
        for case in ['low', 'full', 'bad-db', 'bad-zip', 'fail']:
            card = shutil.copytree(base, root / case)
            run(card, case)
            run(card, 'recover')
            check(card, old)
        for name in ['nxboot/restore23.dat', 'nxboot/restoreH.dat','nxboot/rescue.bin']:
            card = shutil.copytree(base, root / Path(name).stem)
            path = card / name
            path.write_bytes(b'user data')
            run(card, 'invalid-marker')
            run(card, 'recover')
            assert path.read_bytes() == b'user data'
            check(card, old)
        done = shutil.copytree(base, root / 'done')
        installs = run(done, 'install')
        check(done, new)
        assert (done / 'nxboot/rescue.bin').read_bytes() == old['nxboot/gui.bin']
        single = shutil.copytree(done, root / 'single')
        run(single, 'single')
        check(single, dict(new, **{'nxboot/gui.bin':old['nxboot/gui.bin']}))
        # A valid but obsolete marker must not block the next batch or be
        # used instead of a new component journal with a different slot.
        repeated = shutil.copytree(done, root / 'repeated')
        (repeated / 'nxboot/cacheA.db').unlink()
        run(repeated, 'install')
        check(repeated, new)
        run(repeated, 'undo')
        check(repeated, dict(new, **{'nxboot/cacheA.db':None}))
        collision = shutil.copytree(done, root / 'collision')
        (collision / 'atmosphere/package3').write_bytes(b'changed')
        run(collision, 'conflict')
        check(collision, dict(new, **{'atmosphere/package3':b'changed'}))
        rollback = shutil.copytree(done, root / 'rollback')
        undos = run(rollback,'undo')
        check(rollback, old)
        for mode, count, seed in [('install', installs, base), ('undo', undos, done)]:
            for n in range(1,count+1):
                card = shutil.copytree(seed,root / (mode+str(n)))
                run(card, mode, n)
                run(card, 'recover')
                check(card, new if mode=='install' and n==count else old)
            print(mode, count, 'interrupted rename/unlink cases passed')
        print('batch23 OK: staging, power, space, conflict, signature, rollback, user configs')


if __name__ == '__main__':
    main()
