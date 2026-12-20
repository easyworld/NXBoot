#pragma once
#include "monocypher-ed25519.h"
#include "public9.h"
static unsigned cat32(const unsigned char*p){
 return p[0]|p[1]<<8|p[2]<<16|((unsigned)p[3]<<24);
}
static unsigned valid10(const unsigned char*p,unsigned n){
 if(n<1080||n>5120||memcmp(p,"NXC1",4)||cat32(p+8)!=n-968||
    cat32(p+12)!=3||memcmp(p+904,"NXD1",4)||
    crypto_ed25519_check(p+n-64,publisher9,p,n-64))return 0;
 return cat32(p+4);
}
