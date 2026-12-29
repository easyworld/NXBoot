/*
 * hwtest GUI - the CYW4356 firmware and NVRAM out of the console's own HOS.
 * See gui_wlanfw.h for where they are and why; wlanfw_parse.c for the
 * formats. This file is the I/O and the crypto:
 *
 *   prod.keys    sd:/switch/prod.keys, as Lockpick_RCM writes it:
 *                bis_key_02 (SYSTEM), header_key, key_area_key_*_NN
 *   SYSTEM       bdk's BIS layer, keyslots 4/5 as nx_emmc_bis_init picks
 *                for it, read only
 *   NCA header   AES-XTS, Nintendo tweak, sectors 0-5 (keyslots 8/9)
 *   key area     AES-ECB with the key area key (keyslot 10)
 *   ExeFS        AES-CTR done as ECB over counter blocks (keyslot 11), so
 *                nothing depends on how the engine's own CTR mode counts
 *
 * Every keyslot this file loads is cleared before it returns.
 */
#include "gui.h"
#include "gui_wlanfw.h"
#include "wlanfw_parse.h"
#include <libs/compr/lz4.h>
#include <storage/nx_emmc_bis.h>
#include <storage/sd.h>

#define WLAN_TITLE_ID   0x0100000000000016ULL
#define KS_BIS_CRYPT    4
#define KS_BIS_TWEAK    5
#define KS_HDR_CRYPT    8
#define KS_HDR_TWEAK    9
#define KS_KAK          10
#define KS_CTR          11
#define SECTOR          512u
#define CTR_CHUNK       0x10000u

static char *s_why;
static u32 s_why_len;
static void (*s_step)(const char *line);

static int _fail(const char *msg)
{
    if (s_why && s_why_len) {
        u32 n = strlen(msg);
        if (n >= s_why_len)
            n = s_why_len - 1;
        memcpy(s_why, msg, n);
        s_why[n] = 0;
    }
    return -1;
}

/* Retain the original category and add a precise operation. */
static int _detail(const char *msg,const char *detail)
{
    _fail(msg);
    if(s_why && s_why_len && detail){
        u32 n=strlen(s_why);
        const char *parts[]={" | ",detail};
        for(unsigned j=0;j<2;j++)
            for(const char *p=parts[j];*p && n+1<s_why_len;p++)s_why[n++]=*p;
        s_why[n]=0;
    }
    return -1;
}
static void _step(const char *line)
{
    char buf[128];
    s_printf(buf, "gui: wifi: %s\n", line);
    gui_uart_puts(buf);
    if (s_step)
        s_step(line);
}

/* ---- prod.keys -------------------------------------------------------- */

static int _hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char _lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static int _key_name(const char *s, const char *name, u32 n)
{
    for (u32 i = 0; i < n; i++)
        if (_lower(s[i]) != _lower(name[i]))
            return 0;
    return 1;
}

/* `name = hex` on a line of its own, the name matched without regard to
 * case; 0 when found with `len` bytes. */
static int _key(const char *body, const char *name, u8 *out, u32 len)
{
    u32 nl = strlen(name);
    for (const char *p = body; *p; ) {
        const char *s = p;
        while (*s == ' ' || *s == '\t')
            s++;
        if (_key_name(s, name, nl) &&
            (s[nl] == ' ' || s[nl] == '\t' || s[nl] == '=')) {
            const char *q = s + nl;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q++ != '=')
                return -1;
            while (*q == ' ' || *q == '\t')
                q++;
            for (u32 i = 0; i < len; i++) {
                int hi = _hex(q[2 * i]);
                int lo = hi < 0 ? -1 : _hex(q[2 * i + 1]);
                if (hi < 0 || lo < 0)
                    return -1;
                out[i] = (u8)(hi << 4 | lo);
            }
            return 0;
        }
        while (*p && *p != '\n')
            p++;
        if (*p)
            p++;
    }
    return -1;
}

/* ---- SYSTEM, FAT32, read only ------------------------------------------ */

typedef struct {
    u32 spc;            /* sectors per cluster */
    u32 fat_lba;
    u32 data_lba;
    u32 root;
    u32 nclus;
    u8 *clus_buf;
    u32 fat_cached;     /* FAT sector in fat_buf, ~0 when none */
    u8  fat_buf[SECTOR] __attribute__((aligned(64)));
} fat_t;

static fat_t *s_fat;

/* nx_emmc_bis_read: 0 is success. */
static int _bis(u32 lba, u32 n, void *buf)
{
    return nx_emmc_bis_read(lba, n, buf) ? -1 : 0;
}

static int _fat_mount(fat_t *f)
{
    u8 *b = f->fat_buf;
    if (_bis(0, 1, b))
        return _fail("SYSTEM: sector 0 unreadable");
    if (b[510] != 0x55 || b[511] != 0xAA)
        return _fail("SYSTEM: no boot sector");
    u32 bps = b[11] | (b[12] << 8);
    f->spc = b[13];
    u32 rsvd = b[14] | (b[15] << 8);
    u32 nfats = b[16];
    u32 fatsz = b[36] | (b[37] << 8) | (b[38] << 16) | ((u32)b[39] << 24);
    f->root = b[44] | (b[45] << 8) | (b[46] << 16) | ((u32)b[47] << 24);
    u32 total = b[32] | (b[33] << 8) | (b[34] << 16) | ((u32)b[35] << 24);
    const char *format="SYSTEM: not FAT32 (BIS key?)";
    if (bps != SECTOR) return _detail(format,"mount: invalid bytes per sector");
    if (!f->spc) return _detail(format,"mount: zero sectors per cluster");
    if (f->spc & (f->spc-1)) return _detail(format,"mount: cluster size not power of two");
    if (f->spc>128) return _detail(format,"mount: cluster size exceeds limit");
    if (!nfats) return _detail(format,"mount: zero FAT copies");
    if (!fatsz) return _detail(format,"mount: zero FAT size");
    if (f->root<2) return _detail(format,"mount: invalid root cluster");
    f->fat_lba = rsvd;
    f->data_lba = rsvd + nfats * fatsz;
    f->nclus = (total - f->data_lba) / f->spc + 2;
    f->fat_cached = ~0u;
    f->clus_buf = malloc(f->spc * SECTOR);
    return f->clus_buf ? 0 : _detail("out of memory","mount: cluster buffer");
}

enum { FD_OK,FD_MEMORY,FD_START,FD_READ,FD_CHAIN_IO,FD_CHAIN,FD_LIMIT,FD_MISSING,FD_TYPE,FD_COUNT };
static const char *const fd_reason[FD_COUNT]={
    "ok","directory allocation failed","invalid initial cluster","cluster read failed",
    "FAT sector read failed","invalid cluster chain","directory traversal limit",
    "entry missing","entry is not a directory"
};
static u32 _fat_next(fat_t *f, u32 c)
{
    u32 sec = f->fat_lba + c / (SECTOR / 4);
    if (sec != f->fat_cached) {
        if (_bis(sec, 1, f->fat_buf))
            return 0xFFFFFFFFu; /* outside the 28-bit FAT range: I/O failure */
        f->fat_cached = sec;
    }
    u32 i = (c % (SECTOR / 4)) * 4;
    u8 *e = f->fat_buf + i;
    return (e[0] | (e[1] << 8) | (e[2] << 16) | ((u32)e[3] << 24)) & 0x0FFFFFFF;
}

static int _clus_ok(fat_t *f, u32 c)
{
    return c >= 2 && c < f->nclus;
}

static int _fat_read_clus(fat_t *f, u32 c, void *buf)
{
    return _bis(f->data_lba + (c - 2) * f->spc, f->spc, buf);
}

/* Bytes [off, off+len) of the file starting at cluster `first`. */
static int _fat_read(fat_t *f, u32 first, u32 off, void *dst, u32 len)
{
    u32 cs = f->spc * SECTOR;
    u32 c = first;
    if (!_clus_ok(f,c)) return FD_START;
    for (u32 skip = off / cs; skip; skip--) {
        c = _fat_next(f, c);
        if (!_clus_ok(f,c))return c==0xFFFFFFFFu?FD_CHAIN_IO:FD_CHAIN;
    }
    u32 in = off % cs;
    u8 *d = dst;
    while (len) {
        if (!_clus_ok(f,c))return c==0xFFFFFFFFu?FD_CHAIN_IO:FD_CHAIN;
        if (_fat_read_clus(f,c,f->clus_buf))return FD_READ;
        u32 n = cs - in < len ? cs - in : len;
        memcpy(d, f->clus_buf + in, n);
        d += n;
        len -= n;
        in = 0;
        if (len)
            c = _fat_next(f, c);
    }
    return 0;
}

typedef int (*dir_cb_t)(const fat_dirent_t *e, void *ctx);

static int _fat_dir(fat_t *f, u32 clus, dir_cb_t cb, void *ctx)
{
    if(!_clus_ok(f,clus))return FD_START;
    fat_lfn_t st;
    memset(&st, 0, sizeof(st));
    u8 *buf = malloc(f->spc * SECTOR);
    if (!buf)
        return FD_MEMORY;
    int r = FD_LIMIT;
    for (u32 n = 0; n < 4096 && _clus_ok(f, clus); n++) {
        if (_fat_read_clus(f, clus, buf)) {
            r = FD_READ;
            break;
        }
        int w = fat_dir_walk(buf, f->spc * SECTOR, &st, cb, ctx);
        if (w){r=FD_OK;break;}
        clus = _fat_next(f, clus);
        if(clus==0xFFFFFFFFu){r=FD_CHAIN_IO;break;}
        if(clus>=0x0FFFFFF8u){r=FD_OK;break;}
        if(!_clus_ok(f,clus)){r=FD_CHAIN;break;}
    }
    free(buf);
    return r;
}

typedef struct {
    const char *name;
    fat_dirent_t found;
    int ok;
} find_t;

static int _find_cb(const fat_dirent_t *e, void *ctx)
{
    find_t *fd = ctx;
    if (str_ieq(e->name, fd->name)) {
        fd->found = *e;
        fd->ok = 1;
        return 1;
    }
    return 0;
}

static int _fat_lookup(fat_t *f, u32 dir, const char *name, fat_dirent_t *out)
{
    find_t fd = { .name=name };
    int err=_fat_dir(f,dir,_find_cb,&fd);
    if(err)return err;
    if(!fd.ok)return FD_MISSING;
    *out = fd.found;
    return 0;
}

static int _require_dir(fat_t *f,u32 dir,const char *name,fat_dirent_t *out){
    int rc=_fat_lookup(f,dir,name,out);
    if(!rc && !(out->attr & FAT_ATTR_DIR))rc=FD_TYPE;
    if(!rc && !_clus_ok(f,out->clus))rc=FD_START;
    if(!rc)return 0;
    char desc[100];
    s_printf(desc,"lookup %s: %s",name,fd_reason[rc]);
    return _detail("no Contents/registered",desc);
}

static const char *_read_reason(int rc){
    if(rc==FD_MEMORY)return "read buffer allocation failed";
    if(rc>0 && rc<FD_COUNT)return fd_reason[rc];
    return "content processing failed";
}

/* ---- NCA ------------------------------------------------------------- */

typedef struct {
    u32  first;          /* the file's first cluster (the NCA or its 00) */
    u32  size;
    nca_info_t ni;
    u8   hdr[0xC00];
} nca_t;

typedef struct {
    const char *body;    /* prod.keys */
    nca_t      *hit;
    u32         seen;
    u32         decoded; /* headers that came out as NCA3 under header_key */
    u32         program; /* of those, content type 0 (a program NCA)       */
    int         depth;
    u32 dir_errors,part_errors,short_files,read_errors,depth_skips;
    const char *first_op,*first_reason;
} scan_t;

static void _scan_note(scan_t *sc,const char *op,const char *reason){
    if(!sc->first_op){ sc->first_op=op; sc->first_reason=reason; }
}
static int _nca_check(fat_t *f, u32 first, u32 size, scan_t *sc)
{
    static u8 enc[0xC00] __attribute__((aligned(64)));
    nca_t *n = sc->hit;
    if(size<0xC00){sc->short_files++;_scan_note(sc,"header","file too small");return 0;}
    int io=_fat_read(f,first,0,enc,0xC00);
    if(io){sc->read_errors++;_scan_note(sc,"header",fd_reason[io]);return 0;}
    sc->seen++;
    /* The header is XTS over 0x200-byte sectors numbered from 0, with the
     * tweak advanced little-endian, as standard XTS does. bdk's
     * se_aes_crypt_xts() advances it big-endian, which decrypts only the
     * first 16 bytes of each sector; the _nx variant, the BIS layer's, is
     * right. */
    for (u32 sec = 0; sec < 6; sec++) {
        u8 tweak[16] __attribute__((aligned(4)));
        if (se_aes_crypt_xts_sec_nx(KS_HDR_TWEAK, KS_HDR_CRYPT, DECRYPT, sec,
                                    tweak, true, 0, n->hdr + sec * 0x200,
                                    enc + sec * 0x200, 0x200))
            return 0;
    }
    if (nca_parse(n->hdr, &n->ni))
        return 0;                       /* not NCA3: the header_key is wrong */
    sc->decoded++;
    if (n->ni.content_type == 0)
        sc->program++;
    if (n->ni.title_id != WLAN_TITLE_ID || n->ni.content_type != 0)
        return 0;
    n->first = first;
    n->size = size;
    return 1;
}

static int _scan_cb(const fat_dirent_t *e, void *ctx);

static int _scan_dir(fat_t *f, u32 clus, scan_t *sc)
{
    if (sc->depth > 3){sc->depth_skips++;_scan_note(sc,"directory","depth limit");return 0;}
    sc->depth++;
    int io=_fat_dir(f, clus, _scan_cb, sc);
    if(io){sc->dir_errors++;_scan_note(sc,"directory",fd_reason[io]);}
    sc->depth--;
    return sc->hit->first != 0;
}

/* Registered content is Contents/registered/<00..FF dir>/<id>.nca, where the
 * .nca is either a file or, for HOS's concatenation files, a directory with
 * the archive bit holding "00", "01"... Only "00" is needed: the header and
 * the ExeFS sit at the front, and the wlan NCA is a few MB. */
static int _scan_cb(const fat_dirent_t *e, void *ctx)
{
    scan_t *sc = ctx;
    if (e->attr & FAT_ATTR_DIR) {
        if (str_iends(e->name, ".nca")) {
            fat_dirent_t part;
            int io=_fat_lookup(s_fat,e->clus,"00",&part);
            if(io){sc->part_errors++;_scan_note(sc,"part 00",fd_reason[io]);return 0;}
            if (_nca_check(s_fat, part.clus, part.size, sc))
                return 1;
            return 0;
        }
        return _scan_dir(s_fat, e->clus, sc);
    }
    if (str_iends(e->name, ".nca") && _nca_check(s_fat, e->clus, e->size, sc))
        return 1;
    return 0;
}

/* AES-CTR over [abs, abs+len) of the NCA, in place; abs 16-aligned. */
static int _ctr(const nca_t *n, u64 abs, u8 *buf, u32 len)
{
    static u8 ks[CTR_CHUNK] __attribute__((aligned(64)));
    for (u32 done = 0; done < len; ) {
        u32 chunk = len - done < CTR_CHUNK ? len - done : CTR_CHUNK;
        u32 blocks = (chunk + 15) / 16;
        u64 ctr = (abs + done) >> 4;
        for (u32 b = 0; b < blocks; b++) {
            u8 *c = ks + 16 * b;
            memcpy(c, n->ni.ctr_hi, 8);
            u64 v = ctr + b;
            for (int j = 0; j < 8; j++)
                c[15 - j] = (u8)(v >> (8 * j));
        }
        if (se_aes_crypt_ecb(KS_CTR, ENCRYPT, ks, ks, blocks * 16))
            return -1;
        for (u32 i = 0; i < chunk; i++)
            buf[done + i] ^= ks[i];
        done += chunk;
    }
    return 0;
}

/* Read and decrypt [abs, abs+len) of the NCA into dst. */
static int _nca_read(fat_t *f, const nca_t *n, u64 abs, u8 *dst, u32 len)
{
    u64 a = abs & ~0xFULL;
    u32 pre = (u32)(abs - a);
    u32 tot = (pre + len + 15) & ~15u;
    u8 *tmp = malloc(tot);
    if (!tmp)
        return FD_MEMORY;
    int r = _fat_read(f, n->first, (u32)a, tmp, tot);
    if (!r)
        r = _ctr(n, a, tmp, tot);
    if (!r)
        memcpy(dst, tmp + pre, len);
    free(tmp);
    return r;
}

/* ---- the whole way -------------------------------------------------- */

static const char *s_kak_kind[] = { "application", "ocean", "system" };

/* Only cache the WLAN payload and NVRAM. Never replace an existing pair. */
#define WF_PATH "nxboot/wlan_fw.bin"
#define NV_PATH "nxboot/wlan_nvram.txt"
#define WF_TMP "nxboot/wlan_fw.tmp"
#define NV_TMP "nxboot/wlan_nvram.tmp"
static int absent(FRESULT r){return r==FR_NO_FILE||r==FR_NO_PATH;}
static int marker(const u8 *p,u32 n,const char *s){
    u32 k=strlen(s);
    for(u32 i=0;i+k<=n;i++)if(p[i]==(u8)*s&&!memcmp(p+i,s,k))return 1;
    return 0;
}
static int pair_valid(const wlanfw_t *w){
    return w->fw && w->nvram && w->fw_len>=0x20000 && w->fw_len<=0x100000 &&
        w->nvram_len>=64 && w->nvram_len<=0x8000 &&
        marker(w->fw,1024,"DBPP") && marker(w->fw,w->fw_len,"4356a3-roml") &&
        !memcmp(w->nvram,"NVRAMRev=",9);
}
static int load_pair14(wlanfw_t *w,const char *wf,const char *nv,char *why){
    FILINFO a,b;
    FRESULT ra=f_stat(wf,&a),rb=f_stat(nv,&b);
    if(absent(ra)&&absent(rb))return 0;
    if(ra!=FR_OK||rb!=FR_OK){
        if(why)s_printf(why,"stat: firmware fr=%d NVRAM fr=%d",ra,rb);
        return -1;
    }
    const char *bad=(a.fattrib&AM_DIR)?"firmware path is directory":
        (b.fattrib&AM_DIR)?"NVRAM path is directory":
        a.fsize<0x20000?"firmware too small":a.fsize>0x100000?"firmware too large":
        b.fsize<64?"NVRAM too small":b.fsize>0x8000?"NVRAM too large":NULL;
    if(bad){if(why)strcpy(why,bad);return -1;}
    w->fw=sd_file_read(wf,&w->fw_len);
    w->nvram=sd_file_read(nv,&w->nvram_len);
    bad=!w->fw?"firmware read failed":!w->nvram?"NVRAM read failed":
        w->fw_len!=a.fsize?"firmware read size mismatch":
        w->nvram_len!=b.fsize?"NVRAM read size mismatch":
        !marker(w->fw,1024,"DBPP")?"firmware marker absent":
        !marker(w->fw,w->fw_len,"4356a3-roml")?"firmware version absent":
        memcmp(w->nvram,"NVRAMRev=",9)?"NVRAM marker absent":NULL;
    if(!bad)return 1;
    if(why)strcpy(why,bad);
    free(w->fw);free(w->nvram);memset(w,0,sizeof(*w));return -1;
}
/* Cache persistence is optional. Keep its warning separate from the fatal
 * loader result and never report a failure when the RAM copy is valid. */
extern char wifi_cache_warning23[160];
static int cache_warn23(const char *op,const char *path,FRESULT fr){
    s_printf(wifi_cache_warning23,"%s: %s fr=%d",path,op,fr);
    _step(wifi_cache_warning23);
    return 0;
}
static int stage_blob(const char *path,const u8 *p,u32 n){
    FIL file;UINT count=0;
    FRESULT fr=f_open(&file,path,FA_WRITE|FA_CREATE_NEW);
    if(fr!=FR_OK)return cache_warn23("create",path,fr);
    fr=f_write(&file,p,n,&count);
    FRESULT closed=f_close(&file);
    const char *bad=fr!=FR_OK?"write":count!=n?"short write":closed!=FR_OK?"close":NULL;
    if(!bad){
        u32 len=0;
        u8 *back=sd_file_read(path,&len);
        bad=!back?"readback failed":len!=n?"readback size mismatch":memcmp(p,back,n)?"readback differs":NULL;
        free(back);
    }
    if(!bad)return 1;
    f_unlink(path);
    return cache_warn23(bad,path,fr!=FR_OK?fr:closed);
}
static int cache_save(const wlanfw_t *w){
    if(!pair_valid(w))return cache_warn23("cache validation failed","nxboot",FR_OK);
    FRESULT r=f_mkdir("nxboot");
    if(r!=FR_OK && r!=FR_EXIST)return cache_warn23("mkdir","nxboot",r);
    FILINFO info;
    r=f_stat(WF_PATH,&info);
    if(r!=FR_NO_FILE)return cache_warn23(r==FR_OK?"already exists":"stat",WF_PATH,r);
    r=f_stat(NV_PATH,&info);
    if(r!=FR_NO_FILE)return cache_warn23(r==FR_OK?"already exists":"stat",NV_PATH,r);
    if(!stage_blob(WF_TMP,w->fw,w->fw_len))return 0;
    if(!stage_blob(NV_TMP,w->nvram,w->nvram_len)){f_unlink(WF_TMP);return 0;}
    r=f_rename(WF_TMP,WF_PATH);
    if(r!=FR_OK){f_unlink(WF_TMP);f_unlink(NV_TMP);return cache_warn23("rename",WF_PATH,r);}
    r=f_rename(NV_TMP,NV_PATH);
    if(r!=FR_OK){f_unlink(WF_PATH);f_unlink(NV_TMP);return cache_warn23("rename",NV_PATH,r);}
    return 1;
}

/* Never traverse system storage or migrate files for an idle check. */
int cache_only23(wlanfw_t *out){
    if(load_pair14(out,WF_PATH,NV_PATH,NULL)!=1)return 0;
    out->source="SD / nxboot";
    return 1;
}
static int cache_load(wlanfw_t *out){
    char current[80]="absent",legacy[80]="absent";
    int primary=load_pair14(out,WF_PATH,NV_PATH,current);
    if(primary==1){
        out->source="SD / nxboot";
        _step("Source: SD /nxboot");
        s_printf(out->fw_tail,"sd:/" WF_PATH);
        return 1;
    }
    int old=load_pair14(out,"hwtest/wlan_fw.bin","hwtest/wlan_nvram.txt",legacy);
    if(old!=1){
        if(!primary&&!old)return 0;
        char desc[200];
        s_printf(desc,"nxboot: %s | hwtest: %s",current,legacy);
        return _detail("Partial/invalid cache. Files kept.",desc);
    }
    int moved=primary==0&&cache_save(out);
    out->source=moved?"hwtest -> nxboot":"SD / hwtest";
    _step(moved?"Copied pair to /nxboot":"Using legacy pair. Files kept.");
    s_printf(out->fw_tail,"sd:/hwtest/wlan_fw.bin");
    return 1;
}

int wlanfw_extract(wlanfw_t *out, char *why, u32 why_len,
                   void (*step)(const char *line))
{
    wifi_cache_warning23[0]=0;
    s_why = why;
    s_why_len = why_len;
    s_step = step;
    memset(out, 0, sizeof(*out));
    if (why_len)
        why[0] = 0;

    int ret = -1;
    char *body = NULL;
    u32 ksz = 0;
    u8 key[32] __attribute__((aligned(4)));
    link_t gpt;
    bool gpt_parsed = false, bis_open = false;
    fat_t *f = NULL;
    nca_t *n = NULL;
    u8 *nso = NULL, *data = NULL;
    char line[96];

    gui_hw_prepare();
    if (!g_sd_ok) return _detail("No SD card","SD not ready");
    if (sd_mount()) return _detail("No SD card","SD mount failed");
    int cached=cache_load(out);
    if(cached<0)return cached;
    if(cached)return 0;
    FILINFO info;
    FRESULT kr=f_stat("switch/prod.keys",&info);
    if(absent(kr)){_fail("No local prod.keys or cache");return -2;}
    if(kr!=FR_OK){s_printf(line,"stat failed fr=%d",kr);return _detail("Cannot read local prod.keys",line);}
    if(info.fattrib&AM_DIR)return _detail("Cannot read local prod.keys","path is a directory");
    if(!info.fsize)return _detail("Cannot read local prod.keys","empty file");
    if(info.fsize>0x200000)return _detail("Cannot read local prod.keys","file exceeds size limit");
    _step("Source: local SYSTEM");
    char *raw = sd_file_read("switch/prod.keys", &ksz);
    if(!raw)return _fail("Local key file read failed");
    body = malloc(ksz + 1);
    if (!body) {
        memset(raw,0,ksz);
        free(raw);
        _detail("out of memory","local file buffer");
        goto out;
    }
    memcpy(body, raw, ksz);
    body[ksz] = 0;
    memset(raw, 0, ksz);
    free(raw);

    if (_key(body, "bis_key_02", key, 32)) {
        _fail("prod.keys unable to read bis_key_02");
        goto out;
    }
    se_aes_key_set(KS_BIS_CRYPT, key, 16);
    se_aes_key_set(KS_BIS_TWEAK, key + 16, 16);
    if (_key(body, "header_key", key, 32)) {
        _fail("prod.keys unable to read header_key");
        goto out;
    }
    se_aes_key_set(KS_HDR_CRYPT, key, 16);
    se_aes_key_set(KS_HDR_TWEAK, key + 16, 16);

    _step("opening SYSTEM on the eMMC");
    if (!g_emmc_ok) {
        _fail("eMMC did not initialise");
        goto out;
    }
    emmc_set_partition(EMMC_GPP);
    list_init(&gpt);
    emmc_gpt_parse(&gpt);
    gpt_parsed = true;
    emmc_part_t *part = emmc_part_find(&gpt, "SYSTEM");
    u32 sec_cnt = emmc_storage.sec_cnt;
    const char *gpt_problem=!part?"entry absent":!part->lba_start?"zero start":
        part->lba_end<part->lba_start?"end before start":
        (sec_cnt && part->lba_end>=sec_cnt)?"outside storage capacity":NULL;
    if(gpt_problem){_detail("no SYSTEM partition in GPT",gpt_problem);goto out;}
    nx_emmc_bis_init(part, false, 0);
    bis_open = true;

    f = calloc(1, sizeof(*f));
    n = calloc(1, sizeof(*n));
    if (!f || !n) {
        _detail("out of memory",!f?"filesystem context":"archive context");
        goto out;
    }
    s_fat = f;
    _step("mount SYSTEM");
    if (_fat_mount(f))
        goto out;
    fat_dirent_t d;
    _step("lookup Contents");
    if(_require_dir(f,f->root,"Contents",&d))goto out;
    _step("lookup Contents/registered");
    if(_require_dir(f,d.clus,"registered",&d))goto out;

    _step("looking for the wlan NCA");
    scan_t sc = { .body=body,.hit=n };
    _scan_dir(f, d.clus, &sc);
    out->nca_count = sc.seen;
    if (!n->first) {
        /* The counts to the console; the step column fits a short line. */
        char det[96];
        s_printf(det, "[wlanfw] %d NCAs, %d decoded, %d program, none is "
                 "0100000000000016\n", sc.seen, sc.decoded, sc.program);
        DBG_SEND((u8 *)det, strlen(det));
        if (!sc.decoded)
            s_printf(line, "%d NCAs, none decoded", sc.seen);
        else
            s_printf(line, "no wlan NCA in %d decoded", sc.decoded);
        char summary[320];
        s_printf(summary,"scan: seen=%d decoded=%d program=%d directory_errors=%d part_errors=%d short=%d read_errors=%d depth_skips=%d first=%s (%s)",
            sc.seen,sc.decoded,sc.program,sc.dir_errors,sc.part_errors,sc.short_files,sc.read_errors,sc.depth_skips,
            sc.first_op?sc.first_op:"none",sc.first_reason?sc.first_reason:"no file I/O errors");
        _detail(line,summary);
        goto out;
    }
    out->sdk_ver = n->ni.sdk_ver;
    if (n->ni.has_rights_id || n->ni.sec0_fs_type != 1 ||
        n->ni.sec0_hash_type != 2 || n->ni.sec0_enc_type != 3 ||
        n->ni.kak_index > 2) {
        _detail("wlan NCA: odd ExeFS layout",n->ni.has_rights_id?"unsupported rights-managed content":
            n->ni.sec0_fs_type!=1?"unexpected filesystem type":
            n->ni.sec0_hash_type!=2?"unexpected integrity layout":
            n->ni.sec0_enc_type!=3?"unsupported section format":"unsupported archive metadata");
        goto out;
    }

    /* Key area key for this NCA's generation, then its CTR key. */
    {
        u32 rev = n->ni.key_gen ? n->ni.key_gen - 1u : 0u;
        char kn[48];
        s_printf(kn, "key_area_key_%s_%02x", s_kak_kind[n->ni.kak_index], rev);
        /* s_printf prints hex uppercase; prod.keys names are lowercase. */
        for (char *q = kn; *q; q++)
            *q = _lower(*q);
        if (_key(body, kn, key, 16)) {
            s_printf(line, "prod.keys unable to read %s", kn);
            _fail(line);
            goto out;
        }
        se_aes_key_set(KS_KAK, key, 16);
        u8 ctr_key[16] __attribute__((aligned(16)));
        u8 wrapped[16] __attribute__((aligned(16)));
        memcpy(wrapped, n->ni.key_area + 2 * 16, 16);
        if (se_aes_crypt_ecb(KS_KAK, DECRYPT, ctr_key, wrapped, 16)) {
            _fail("security engine: key area");
            goto out;
        }
        se_aes_key_set(KS_CTR, ctr_key, 16);
        memset(ctr_key, 0, sizeof(ctr_key));
    }

    _step("reading the ExeFS");
    u64 pfs = n->ni.sec0_start + n->ni.pfs0_off;
    u8 *ph = malloc(0x1000);
    if (!ph) {
        _detail("out of memory","ExeFS header buffer");
        goto out;
    }
    u64 m_off = 0, m_size = 0;
    u32 need = 0;
    const char *why_format=NULL;
    int io=_nca_read(f,n,pfs,ph,0x1000);
    int pr=io?0:pfs0_find_detail(ph,0x1000,"main",&m_off,&m_size,&need,&why_format);
    free(ph);
    if(io){_detail("cannot read the ExeFS",_read_reason(io));goto out;}
    if(pr){
        _detail(pr==1?"ExeFS header too large":"ExeFS is not a PFS0 with main (wrong key area key?)",why_format);
        goto out;
    }

    _step("unpacking main's .data");
    u8 nh[0x100] __attribute__((aligned(16)));
    nso_seg_t seg;
    io=_nca_read(f,n,pfs+m_off,nh,sizeof(nh));
    if(io){_detail("main header read failed",_read_reason(io));goto out;}
    if(nso_data_segment_detail(nh,&seg,&why_format)){
        _detail("main is not an NSO",why_format);goto out;
    }
    if(seg.file_off+(u64)seg.comp_size>m_size){
        _fail("main: data segment exceeds file size");goto out;
    }
    nso = malloc(seg.comp_size);
    data = malloc(seg.size);
    if (!nso || !data) {
        _detail("out of memory",!nso?"main input buffer":"main output buffer");
        goto out;
    }
    io=_nca_read(f,n,pfs+m_off+seg.file_off,nso,seg.comp_size);
    if(io){
        _detail("cannot read main's .data",_read_reason(io));
        goto out;
    }
    if (seg.compressed) {
        int got = LZ4_decompress_safe((const char *)nso, (char *)data,
                                      seg.comp_size, seg.size);
        if (got != (int)seg.size) {
            s_printf(line,"LZ4 %s: result=%s%d expected=%d",got<0?"failed":"size mismatch",got<0?"-":"",got<0?0u-(u32)got:(u32)got,seg.size);
            _detail("main's .data won't unpack",line);
            goto out;
        }
    } else {
        memcpy(data, nso, seg.size);
    }

    _step("finding firmware and NVRAM");
    wlan_blobs_t b;
    int lr = wlanfw_locate_detail(data, seg.size, &b,&why_format);
    if (lr) {
        static const char *what[] = { "", "no NVRAM text", "no DBPP marker",
            "no firmware start", "no 4356a3-roml version string",
            "firmware or NVRAM size not plausible" };
        _detail(what[lr],why_format);
        goto out;
    }
    out->fw = malloc(b.fw_len);
    out->nvram = malloc(b.nv_len + 1);
    if (!out->fw || !out->nvram) {
        _detail("out of memory",!out->fw?"firmware output":"NVRAM output");
        goto out;
    }
    memcpy(out->fw, data + b.fw_off, b.fw_len);
    out->fw_len = b.fw_len;
    memcpy(out->nvram, data + b.nv_off, b.nv_len);
    out->nvram[b.nv_len] = 0;
    out->nvram_len = b.nv_len;
    u32 tl = b.fw_off + b.fw_len - b.tail_off;
    if (tl > sizeof(out->fw_tail) - 1)
        tl = sizeof(out->fw_tail) - 1;
    memcpy(out->fw_tail, data + b.tail_off, tl);
    out->fw_tail[tl] = 0;
    s_printf(line, "NVRAM %d bytes", b.nv_len);   /* the caller logs the fw */
    _step(line);
    ret = 0;

out:
    if (ret) {
        free(out->fw);
        free(out->nvram);
        out->fw = out->nvram = NULL;
    }
    free(nso);
    free(data);
    if (f)
        free(f->clus_buf);
    free(f);
    free(n);
    s_fat = NULL;
    if (bis_open)
        nx_emmc_bis_end();
    if (gpt_parsed)
        gpt_free_bounded(&gpt);
    memset(key, 0, sizeof(key));
    if (body) {
        memset(body, 0, ksz);
        free(body);
    }
    se_aes_key_clear(KS_BIS_CRYPT);
    se_aes_key_clear(KS_BIS_TWEAK);
    se_aes_key_clear(KS_HDR_CRYPT);
    se_aes_key_clear(KS_HDR_TWEAK);
    se_aes_key_clear(KS_KAK);
    se_aes_key_clear(KS_CTR);
    if(!ret){
        if(cache_save(out)){
            out->source="SYSTEM / saved";
            _step("Saved both files to /nxboot");
        } else {
            out->source="SYSTEM / NOT SAVED";
            _step("Cache failed. Using RAM only");
        }
    }
    return ret;
}

