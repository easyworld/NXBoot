/* This is a local, explicitly remembered WPA2 network. The SD profile
 * contains an authenticated, board-bound PSK, never the typed password.
 * Public chip identifiers deter accidental reuse on another board. They
 * are NOT hardware secrets. Treat the file as a network credential. */
#include "monocypher.h"
#include "../cpu_wifi/wpa.h"
#ifndef TEST_PROFILE13
#include <soc/t210.h>
#include <soc/fuse.h>
static void device13(u8 *key,unsigned domain){
    u32 parts[]={domain,FUSE(FUSE_OPT_VENDOR_CODE),FUSE(FUSE_OPT_FAB_CODE),
        FUSE(FUSE_OPT_LOT_CODE_0),FUSE(FUSE_OPT_LOT_CODE_1),FUSE(FUSE_OPT_WAFER_ID),
        FUSE(FUSE_OPT_X_COORDINATE),FUSE(FUSE_OPT_Y_COORDINATE)};
    crypto_blake2b(key,32,(const u8*)parts,sizeof parts);
    crypto_wipe(parts,sizeof parts);
}
#endif
unsigned board13(void){
    u8 bytes[32];unsigned id;
    device13(bytes,0x31444942u);
    memcpy(&id,bytes,4);crypto_wipe(bytes,sizeof bytes);return id;
}
#define PROFILE13 "nxboot/wifi.dat"
#define STAGE13 "nxboot/wifi.new"
#define PREV13 "nxboot/wifi.old"
#define OPTIONS13 "nxboot/prefs.dat"
#define OPT_OLD13 "nxboot/prefs.old"
#define OPT_NEW13 "nxboot/prefs.new"
static int erase13(const char *path);
/* NXW2 appends the last authenticated access point inside the sealed
 * record. All fields have byte alignment, chanspec is little endian.
 * NXW1 reads as the same credentials with an empty AP hint. */
typedef struct {u8 bssid[6],spec[2];} ap16_t;
typedef struct {char ssid[33];u8 psk[32];ap16_t ap;} network13_t;
typedef struct {u8 magic[4],nonce[24],mac[16],data[sizeof(network13_t)];} sealed13_t;
_Static_assert(__builtin_offsetof(network13_t,ap)==65&&sizeof(network13_t)==73,"Wi-Fi profile layout");
typedef struct {u32 magic,disable;int zone;u32 checksum;} preferences13_t;
static int zone13=2000,disabled13=0;
static int zone_ok13(int z){return z==2000||z==2001||(z>=-720&&z<=840&&z%15==0);}
static void prefs_load13(void){
    preferences13_t p;disabled13=0;zone13=2000;
    if(!g_sd_ok||sd_mount()){disabled13=1;return;}
    int n=read_time13(OPTIONS13,&p,sizeof p);
    if(!n){
        n=read_time13(OPT_OLD13,&p,sizeof p);
        if(!n)return;
        if(n>0&&f_rename(OPT_OLD13,OPTIONS13)!=FR_OK)n=-1;
    }
    if(n!=sizeof p||p.magic!=0x3150584eu||p.disable>1||!zone_ok13(p.zone)||
       checksum13(&p,sizeof p-4)!=p.checksum){disabled13=1;zone13=2001;return;}
    disabled13=p.disable;zone13=p.zone;
}
static int prefs_save13(int disable,int z){
    if(!g_sd_ok||sd_mount()||!zone_ok13(z))return 0;
    preferences13_t p={0x3150584eu,disable,z,0};
    p.checksum=checksum13(&p,sizeof p-4);
    FILINFO st;
    FRESULT present=f_stat(OPTIONS13,&st);
    if(present!=FR_OK&&present!=FR_NO_FILE)return 0;
    if(!erase13(OPT_NEW13)||!write_time13(OPT_NEW13,&p,sizeof p,0))return 0;
    if(present==FR_OK&&(!erase13(OPT_OLD13)||f_rename(OPTIONS13,OPT_OLD13)!=FR_OK))return 0;
    if(f_rename(OPT_NEW13,OPTIONS13)!=FR_OK){
        if(present==FR_OK)f_rename(OPT_OLD13,OPTIONS13);
        return 0;
    }
    erase13(OPT_OLD13);
    disabled13=disable;zone13=z;return 1;
}
/* NXW3 stores 2..5 ordered, fixed-size NXW2 entries under one authenticated
 * envelope. The ciphertext length determines the count. A lone entry uses
 * NXW2, so a read never rewrites a working older SD card. */
#include "networks23.h"
typedef struct {network13_t row[NETWORKS23_MAX];} book23_t;
typedef struct {u8 magic[4],nonce[24],mac[16],data[sizeof(book23_t)];} sealed23_t;
#define HEADER23 __builtin_offsetof(sealed23_t,data)
_Static_assert(HEADER23==44&&sizeof(sealed23_t)==409,"Wi-Fi list layout");
/* Compare the public nonce before editing an index. Replacing the SD card
 * or reordering the list must not silently edit a different network. */
static u8 generation23[16];
static int unseal23(const char *path,book23_t *out){
    sealed23_t f;u8 key[32];
    memset(out,0,sizeof *out);
    int n=read_time13(path,&f,sizeof f);
    if(!n)return 0;
    if(n<=(int)HEADER23)return -1;
    unsigned len=n-HEADER23;
    int count=1;
    if(len==sizeof(network13_t)&&!memcmp(f.magic,"NXW2",4))count=1;
    else if(len==sizeof(network13_t)-sizeof(ap16_t)&&!memcmp(f.magic,"NXW1",4))count=1;
    else if(len>=2*sizeof(network13_t)&&len%sizeof(network13_t)==0&&!memcmp(f.magic,"NXW3",4))
        count=len/sizeof(network13_t);
    else return -1;
    device13(key,0x3157504eu);
    int ok=!crypto_aead_unlock((u8*)out,f.mac,key,f.nonce,f.magic,4,f.data,len);
    crypto_wipe(key,sizeof key);
    for(int i=0;ok&&i<count;i++){
        const char *name=out->row[i].ssid;
        if(!name[0]||name[32])ok=0;
        for(int j=0;ok&&j<i;j++)if(!strcmp(name,out->row[j].ssid))ok=0;
    }
    if(!ok)crypto_wipe(out,sizeof *out);
    else memcpy(generation23,f.nonce,sizeof generation23);
    return ok?count:-1;
}
static int erase13(const char *path){
    FRESULT r=f_unlink(path);
    return r==FR_OK||r==FR_NO_FILE||r==FR_NO_PATH;
}
static int forget13(void){
    if(!g_sd_ok||sd_mount())return 0;
    /* Never let interrupted deletion restore a previous credential. */
    /* Also clear legacy slots when explicitly forgetting this network.
     * Otherwise a pre-migration .old could resurrect it on next boot. */
    return erase13("nxwifi/wifi.old")&&erase13("nxwifi/wifi.new")&&erase13("nxwifi/wifi.dat")&&
           erase13(PREV13)&&erase13(STAGE13)&&erase13(PROFILE13);
}
static int read_book23(book23_t *out){
    memset(out,0,sizeof *out);
    if(!g_sd_ok||sd_mount())return -1;
    int n=unseal23(PROFILE13,out);
    if(n==0){
        int old=unseal23(PREV13,out);
        if(old>0&&f_rename(PREV13,PROFILE13)!=FR_OK){
            crypto_wipe(out,sizeof *out);return -1;
        }
        n=old;
    }
    return n;
}
static int read_slot23(network13_t *out,int slot){
    book23_t book;
    int n=read_book23(&book);
    memset(out,0,sizeof *out);
    if(slot>=0&&slot<n)*out=book.row[slot];
    else if(n>0)n=-1;
    crypto_wipe(&book,sizeof book);
    return n;
}
static int profile13(network13_t *out){
    int n=read_slot23(out,0);
    return n>0?1:n;
}
/* Foreground session only. No credentials persist between attempts. */
static int candidate23,next_slot23,available23,compat_used23;
static void begin_saved23(void){
    candidate23=available23=compat_used23=0;
    next_slot23=1;
}
static int selected_saved23(network13_t *out){
    available23=read_slot23(out,candidate23);
    return available23>0;
}
static void load_hint16(const network13_t *net){
    W->hint_chanspec16=0;
    memset((void*)W->hint_bssid16,0,sizeof W->hint_bssid16);
    unsigned cs=net->ap.spec[0]|(net->ap.spec[1]<<8);
    if(disabled13||!valid_hint16(net->ap.bssid,cs))return;
    memcpy((void*)W->hint_bssid16,net->ap.bssid,sizeof net->ap.bssid);
    W->hint_chanspec16=cs;
}
static int set_ap16(network13_t *net,const u8 *bssid,unsigned cs){
    if(!valid_hint16(bssid,cs))return 0;
    ap16_t ap={.spec={(u8)cs,(u8)(cs>>8)}};
    memcpy(ap.bssid,bssid,sizeof ap.bssid);
    if(!memcmp(&net->ap,&ap,sizeof ap))return 0;
    net->ap=ap;
    return 1;
}
static int commit_book23(const book23_t *book,int count,int old){
    if(count<1||count>NETWORKS23_MAX)return 0;
    sealed23_t f={.magic={'N','X','W','2'}};
    if(count>1)f.magic[3]='3';
    const unsigned len=count*sizeof(network13_t);
    book23_t check={0};
    u8 key[32],nonce[32] __attribute__((aligned(64)))={0};
    int ok=0;
    if(se_rng_pseudo(nonce,sizeof nonce)||!memcmp(nonce,nonce+16,16))goto done;
    memcpy(f.nonce,nonce,24);
    device13(key,0x3157504eu);
    crypto_aead_lock(f.data,f.mac,key,f.nonce,f.magic,4,(const u8*)book,len);
    if(!erase13(STAGE13)||!write_time13(STAGE13,&f,HEADER23+len,0)||
        unseal23(STAGE13,&check)!=count||memcmp(book,&check,len))goto done;
    if(!erase13(PREV13)||(old&&f_rename(PROFILE13,PREV13)!=FR_OK))goto done;
    if(f_rename(STAGE13,PROFILE13)!=FR_OK){
        if(old)f_rename(PREV13,PROFILE13);
        goto done;
    }
    ok=erase13(PREV13);
done:
    if(!ok)erase13(STAGE13);
    crypto_wipe(&check,sizeof check);crypto_wipe(key,sizeof key);
    return ok;
}
static void prefer23(book23_t *book,int i){
    network13_t first=book->row[i];
    for(;i>0;i--)book->row[i]=book->row[i-1];
    book->row[0]=first;
    crypto_wipe(&first,sizeof first);
}
static int locate23(const book23_t *book,int count,const char *ssid){
    for(int i=0;i<count;i++)if(!strcmp(ssid,book->row[i].ssid))return i;
    return count;
}
static int room_for23(const char *ssid){
    book23_t book;
    int n=read_book23(&book);
    int room=locate23(&book,n,ssid)<NETWORKS23_MAX;
    crypto_wipe(&book,sizeof book);
    return room;
}
static int remember13(const char*ssid,const char*password){
    unsigned len=strlen(ssid),plen=strlen(password);
    if(!len||len>32||plen<8||plen>63)return 0;
    book23_t book;
    network13_t net={0};
    int ok=0,old=read_book23(&book);
    if(old<0)goto done;
    int slot=locate23(&book,old,ssid);
    if(slot==NETWORKS23_MAX)goto done; /* Never silently evict a credential. */
    memcpy(net.ssid,ssid,len);
    wpa_pmk(password,plen,(const u8*)ssid,len,net.psk);
    int same=slot<old&&!crypto_verify32(net.psk,book.row[slot].psk);
    if(same)net.ap=book.row[slot].ap;
    int changed=set_ap16(&net,(const u8*)W->join_bssid,W->connected_chanspec16);
    book.row[slot]=net;
    prefer23(&book,slot);
    ok=(!slot&&same&&!changed)||commit_book23(&book,old+(slot==old),old);
done:
    crypto_wipe(&net,sizeof net);crypto_wipe(&book,sizeof book);
    return ok;
}
/* Auto-join after DHCP: refresh only the profile we actually used.
 * A failed hint write must leave the old credentials usable. */
static void remember_ap16(const char *ssid,const u8 *bssid,unsigned chanspec){
    if(disabled13||!W->use_saved13)return;
    book23_t book;
    int n=read_book23(&book),slot=locate23(&book,n,ssid);
    if(slot<n&&!crypto_verify32(book.row[slot].psk,(const u8*)W->saved_psk13)){
        int changed=set_ap16(&book.row[slot],bssid,chanspec);
        if(slot||changed){
            prefer23(&book,slot);
            commit_book23(&book,n,1);
        }
    }
    crypto_wipe(&book,sizeof book);
}
int change_saved23(const networks23_t *view,int slot,int forget){
    book23_t book;
    int ok=0,n=read_book23(&book);
    if(slot<0||slot>=n||memcmp(view->generation,generation23,sizeof generation23))goto done;
    if(forget){
        if(n==1){ok=forget13();goto done;}
        for(int i=slot;i<n-1;i++)book.row[i]=book.row[i+1];
        --n;
    }else{
        if(!slot){ok=1;goto done;}
        prefer23(&book,slot);
    }
    ok=commit_book23(&book,n,1);
done:
    crypto_wipe(&book,sizeof book);
    return ok;
}
