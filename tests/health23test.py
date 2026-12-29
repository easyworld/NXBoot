"""Check the device page's battery labels with simulated fuel-gauge readings."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory


HARNESS = r'''
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#define s_printf sprintf
#include "health23.h"

static void check(int full,int design,const char *expected,const char *raw){
    char health[32],capacities[150],note[150];
    battery_text23(full,design,health,capacities);
    battery_note23(full,design,note);
    assert(!strcmp(health,expected));
    assert(!strcmp(capacities,raw));
    if(!strcmp(expected,"未知"))assert(strstr(note,"未获取完整"));
    else if(full>design)assert(strstr(note,"电量计") && !strstr(note,"异常"));
    else assert(strstr(note,"电池健康按"));
}
int main(void){
    char note[150];
    check(6606,4667,"无法估算","6606 / 4667 mAh");
    battery_note23(6606,4667,note);
    assert(strstr(note,"141.5%") && strstr(note,"更换电芯"));
    check(3494,3600,"97%","3494 / 3600 mAh");
    check(3600,3600,"100%","3600 / 3600 mAh");
    check(3601,3600,"无法估算","3601 / 3600 mAh");
    battery_note23(3601,3600,note);
    assert(strstr(note,"略高") && !strchr(note,'%'));
    check(3602,3600,"无法估算","3602 / 3600 mAh");
    battery_note23(3602,3600,note);
    assert(strstr(note,"100.1%"));
    check(3780,3600,"无法估算","3780 / 3600 mAh");
    check(3781,3600,"无法估算","3781 / 3600 mAh");
    check(6606,7000,"94%","6606 / 7000 mAh");
    check(0,3600,"未知","-- / 3600 mAh");
    check(3494,0,"未知","3494 / -- mAh");
    check(0,0,"未知","未知");
    check(10000,4667,"未知","-- / 4667 mAh");
    check(INT_MAX,INT_MIN,"未知","未知");
    check(1,9999,"<1%","1 / 9999 mAh");
    puts("PASS 14 battery display cases, including capacity ratios, replacement cells and missing readings");
    return 0;
}
'''


if __name__ == '__main__':
    gui = Path(__file__).resolve().parents[1] / 'hw' / 'gui'
    with TemporaryDirectory() as tmp:
        Path(tmp, 'health.c').write_text(HARNESS, encoding='utf-8')
        run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',
             '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I', str(gui),
             'health.c', '-o', 'health'], check=True, cwd=tmp)
        run(['./health'], check=True, cwd=tmp)
