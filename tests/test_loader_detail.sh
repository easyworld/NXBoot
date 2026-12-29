#!/bin/sh
set -eu
cd "$(dirname "$0")"/../hw
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags="-DWLANFW_HOST -Igui -Wall -Wextra -g -O1 -fsanitize=address,undefined -no-pie"
cc $flags host_tools/test_wlanfw.c gui/wlanfw_parse.c -o "$tmp/parse"
"$tmp/parse"
# Build the production FAT routines against an in-memory block device.
{
cat <<'EOF'
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include "wlanfw_parse.h"
#define SECTOR 512u
#define s_printf sprintf
static unsigned char block[512];
static int fail_at=-1;
static int nx_emmc_bis_read(u32 lba,u32 count,void *p){
    assert(count==1);
    if(lba==(u32)fail_at)return 1;
    memcpy(p,block,512);return 0;
}
EOF
sed -n '/^static char \*s_why;/,/^static void _step(/{ /^static void _step(/!p; }' gui/gui_wlanfw.c
sed -n '/SYSTEM, FAT32, read only/,/^static const char \*_read_reason/{ /^static const char \*_read_reason/!p; }' gui/gui_wlanfw.c
cat <<'EOF'
int main(void){
    char why[512];
    s_why=why;s_why_len=sizeof why;
    fat_t f={.spc=1,.nclus=100,.data_lba=20,.fat_lba=8,.fat_cached=~0u};
    s_fat=&f;
    fat_dirent_t d;
    assert(_require_dir(&f,2,"Contents",&d));
    assert(strstr(why,"lookup Contents: entry missing"));
    fail_at=20;
    assert(_require_dir(&f,2,"registered",&d));
    assert(strstr(why,"lookup registered: cluster read failed"));
    fail_at=-1;
    memcpy(block,"CONTENTS   ",11);block[26]=3;
    assert(_require_dir(&f,2,"Contents",&d));
    assert(strstr(why,"entry is not a directory"));
    block[11]=FAT_ATTR_DIR;
    assert(!_require_dir(&f,2,"Contents",&d));
    block[26]=0;
    assert(_require_dir(&f,2,"Contents",&d));
    assert(strstr(why,"invalid initial cluster"));
    memset(block,0xe5,sizeof block);fail_at=8;
    assert(_require_dir(&f,2,"registered",&d));
    assert(strstr(why,"FAT sector read failed"));
    fail_at=-1;memset(block,0,sizeof block);
    assert(_fat_mount(&f)&&strstr(why,"no boot sector"));
    block[510]=0x55;block[511]=0xaa;
    assert(_fat_mount(&f)&&strstr(why,"bytes per sector"));
    block[12]=2;
    assert(_fat_mount(&f)&&strstr(why,"zero sectors per cluster"));
    block[13]=3;
    assert(_fat_mount(&f)&&strstr(why,"power of two"));
    const char *why_format=0;
    u64 off=0,size=0;u32 need=0;
    memset(block,0,sizeof block);
    assert(pfs0_find_detail(block,512,"main",&off,&size,&need,&why_format)<0 && strstr(why_format,"magic"));
    memcpy(block,"PFS0",4);
    assert(pfs0_find_detail(block,512,"main",&off,&size,&need,&why_format)<0 && strstr(why_format,"empty"));
    nso_seg_t seg;
    memcpy(block,"NSO0",4);
    assert(nso_data_segment_detail(block,&seg,&why_format)<0 && strstr(why_format,"zero"));
    u8 buf[64];
    assert(!wlanfw_nvram_detail(block,0,buf,sizeof buf,&why_format)&&strstr(why_format,"no valid"));
    assert(!wlanfw_nvram_detail((u8*)"foo=bar",7,buf,3,&why_format)&&strstr(why_format,"entry exceeds"));
    puts("PASS synthetic FAT directory, mount, file header and NVRAM failure paths");
}
EOF
} > "$tmp/fat.c"
cc $flags -Wno-unused-variable -Wno-unused-function "$tmp/fat.c" gui/wlanfw_parse.c -o "$tmp/fat"
"$tmp/fat"
# prod.keys names are lowercase; lookup must not depend on hex letter case.
{
cat <<'EOF'
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include "wlanfw_parse.h"
EOF
sed -n '/^static int _hex/,/^\/\* ---- SYSTEM/{ /^\/\* ---- SYSTEM/!p; }' gui/gui_wlanfw.c
cat <<'EOF'
int main(void){
    const char *body="bis_key_02 = 0000000000000000000000000000000000000000000000000000000000000000\r\n"
                     "key_area_key_application_0f = 000102030405060708090a0b0c0d0e0f\r\n"
                     "key_area_key_application_0a = 101112131415161718191a1b1c1d1e1f\r\n"
                     "key_area_key_application_0d = 0011\r\n";
    u8 key[16];
    assert(!_key(body,"key_area_key_application_0F",key,16));
    assert(key[0]==0 && key[15]==0x0f);
    assert(!_key(body,"key_area_key_application_0f",key,16));
    assert(key[0]==0 && key[15]==0x0f);
    assert(!_key(body,"key_area_key_application_0A",key,16));
    assert(key[0]==0x10 && key[15]==0x1f);
    assert(_key(body,"key_area_key_application_0e",key,16));
    assert(_key(body,"key_area_key_application_0D",key,16));
    puts("PASS prod.keys lookup accepts lowercase and uppercase key names");
}
EOF
} > "$tmp/key.c"
cc $flags -Wno-unused-variable -Wno-unused-function "$tmp/key.c" gui/wlanfw_parse.c -o "$tmp/key"
"$tmp/key"
