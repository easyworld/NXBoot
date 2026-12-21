"""Offline simulations of the production SNTP, cached time and catalog controls.
Requires Python 3 and GCC. All time and networking are synthetic.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess


def section(source, start, stop):
    left = source.index(start)
    return source[left:source.index(stop, left)]


root = Path(__file__).resolve().parents[1]
src = (root / "download.c").read_text()
clock = (root / "hw/gui/time13.h").read_text()
test = r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "hw/wifi_mbox.h"
static wifi_mbox_t box;
#define W (&box)
#define NOW 1800000000u
static unsigned tick, activity, generation, deadline12=600000, retries14;
static int custom14, meta, failed, rng;
static char url[512], requested[192];
typedef uint32_t ip_addr_t, u32, rtc_time_t;
typedef uint16_t u16_t;
typedef int err_t;
#define ERR_OK 0
#define ERR_INPROGRESS -1
#define IP_ADDR_ANY NULL
#define ip_addr_cmp(a,b) (*(a)==*(b))
#define ip_addr_isany(a) (!*(a))
#define ip_addr_ismulticast(a) 0
#define ip_addr_isbroadcast(a,b) 0
#define PBUF_TRANSPORT 1
#define PBUF_RAM 0
#define MBEDTLS_X509_BADCERT_EXPIRED 1
#define MBEDTLS_X509_BADCERT_FUTURE 512
static uint32_t sys_now(void){return tick;}
static int mbedtls_ctr_drbg_random(int *s,void*p,unsigned n){memset(p,++*s,n);return 0;}
static struct pbuf{unsigned tot_len;unsigned char data[48];} buf={48,{0}};
static struct pbuf *pbuf_alloc(int p,unsigned n,int m){return &buf;}
static unsigned pbuf_copy_partial(struct pbuf*p,void*d,unsigned n,int i){memcpy(d,p->data+i,n);return n;}
static int pbuf_take(struct pbuf*p,void*d,unsigned n){memcpy(p->data,d,n);return ERR_OK;}
static void pbuf_free(struct pbuf*p){}
static struct udp_pcb{int dummy;} udp;
static struct udp_pcb*udp_new(void){return &udp;}
static int udp_bind(struct udp_pcb*u,void*a,int p){return ERR_OK;}
static void udp_remove(struct udp_pcb*u){}
#define udp_recv(u,cb,arg) ((void)0)
#define udp_sendto(u,p,a,port) ERR_OK
typedef void (*Callback)(const char*,const ip_addr_t*,void*);
static int dns_gethostbyname(const char*,ip_addr_t*,Callback,void*);
static void pump(void);

static const char *clock_source;
static int g_sd_ok=1;
static int sd_mount(void){return 0;}
static unsigned board13(void){return 1234;}
static u32 rtc13(rtc_time_t*t){return *t;}
static void max77620_rtc_epoch_to_date(u32 t,rtc_time_t*out){*out=t;}
""" + section(clock, "static int valid_utc13(", "static u32 rtc13(") + section(
    clock, "typedef struct {u32 magic,id", "static u32 checksum13(") + r"""
static stamp13 saved={0x3143544eu,1234,1,NOW-500,NOW,123};
static u32 checksum13(const void*p,u32 len){return 123;}
static int read_time13(const char*name,void*d,unsigned n){memcpy(d,&saved,n);return n;}
""" + section(clock, "static int load_stamp13(", "typedef struct {u32 magic,oldlen") + section(
    src, "static int suffix14(", "static void wipe14(") + section(
    src, "static int official14(", "static void asset_url14(") + section(
    src, "static uint32_t phase_start16", "static int fetch(void)") + section(
    src, "static void prefetched16(", "static int transfer(void)") + r"""
static unsigned responses, duplicate, corrupted, skew[NSERV], attempts, tls_flags, dns_err;
static int dns_gethostbyname(const char*host,ip_addr_t*a,Callback cb,void*arg){
 if(cb==prefetched16){strcpy(requested,host);return ERR_INPROGRESS;}
 unsigned i=(uintptr_t)arg%NSERV;
 assert(cb==ntp_dns&&!strcmp(servers[i],host));
 ip_addr_t ip=(duplicate&&i==1)?1:i+1;
 if(i==1){*a=ip;return ERR_OK;}
 cb(host,&ip,arg);
 return ERR_INPROGRESS;
}
static void pump(void){
 tick++;
 for(unsigned i=0;i<NSERV;i++){
  sample *v=&samples[i];
  if(!(responses&(1u<<i))||v->state!=3||tick-v->sent!=30)continue;
  unsigned char *b=buf.data;
  memset(b,0,48);b[0]=0x24;b[1]=1;
  memcpy(b+24,v->cookie,8);
  if(corrupted&(1u<<i))b[24]^=1;
  uint32_t t=NOW+2208988800u+tick/1000+skew[i];
  for(int j=0;j<4;j++)b[43-j]=t>>(j*8);
  ntp_rx(NULL,&udp,&buf,&v->addr,123);
 }
}
static int fetch(void){
 attempts++;
 W->verify=0;
 catalog_phase16(1);
 if(dns_err)return -1;
 tick++;catalog_phase16(2);tick+=2;catalog_phase16(3);tick+=3;
 if(attempts==1 && tls_flags){W->verify=tls_flags;return -1;}
 catalog_phase16(4);tick+=4;return 1;
}
static void release_connection(void){}
static int transfer(void){return fetch()==1;}
#define REQUIRE(expr) do{if(!(expr))return -1;}while(0)
#define TOTAL W->total
""" + section(src, "static void reset12(", "/* Association, lease") + r"""
""" + section(src, "static int catalog16(", "static int run(net_t*lease)") + r"""
static void reset(unsigned replies){
 memset(W,0,sizeof *W);W->epoch=NOW;responses=replies;
 memset(skew,0,sizeof skew);requested[0]=0;
 duplicate=corrupted=attempts=dns_err=tls_flags=custom14=tick=retries14=0;
}
int main(void){
 rtc_time_t raw=saved.rtc+86400;
 get_tls_time(&raw);assert(W->recent_time16&&W->epoch==NOW+86400);
 raw=saved.rtc+86401;get_tls_time(&raw);assert(!W->recent_time16&&W->epoch==NOW+86401);
 raw=saved.rtc-1;get_tls_time(&raw);assert(!W->recent_time16&&W->epoch==saved.rtc-1);
 raw=saved.rtc;saved.id++;get_tls_time(&raw);assert(!W->recent_time16&&W->epoch==saved.rtc);
 saved.id--;saved.crc++;get_tls_time(&raw);assert(!W->recent_time16);
 reset(0);prefetch_catalog16();assert(!strcmp(requested,"raw.githubusercontent.com"));
 custom14=1;strcpy(W->source_token,"private");strcpy(W->source_url,"https://example.org/path/");
 prefetch_catalog16();assert(!strcmp(requested,"example.org"));
 requested[0]=0;strcpy(W->source_url,"https://raw.githubusercontent.com/path/");
 prefetch_catalog16();assert(!requested[0]);
 reset(0);prefetch_catalog16();assert(tick==0);
 assert(!ntp_sync(0)&&tick==4550&&W->ntp_status==3);
 prefetched16(requested,NULL,NULL); /* A stale prefetch failure cannot fail a later request. */
 assert(!failed&&catalog16(0)==1&&W->catalog_ms16==10&&!W->catalog_retries16);

 reset(3);assert(!ntp_sync(0)&&W->ntp_status==2&&W->ntp_ms16==30&&W->ntp_votes==2);
 reset(5);assert(!ntp_sync(0)&&W->ntp_status==2&&tick==280);
 reset(7);duplicate=1;assert(!ntp_sync(0)&&W->ntp_status==2&&tick==280&&W->ntp_votes==3);
 reset(3);corrupted=2;assert(!ntp_sync(0)&&W->ntp_status==3&&tick==4550&&W->ntp_votes==1);
 reset(0);assert(ntp_sync(1)&&W->ntp_status==3&&tick==600&&W->epoch==NOW);
 reset(1);skew[0]=31;assert(!ntp_sync(1)&&W->ntp_status==3&&tick==4550);
 reset(3);skew[1]=6;assert(!ntp_sync(1)&&W->ntp_status==3&&tick==4550);
 reset(11);skew[1]=6;assert(!ntp_sync(1)&&W->ntp_status==2&&tick==680);
 samples[0].state=1;ntp_dns("",NULL,(void*)((ntp_round16-1)*NSERV));assert(samples[0].state==1);

 reset(3);tls_flags=MBEDTLS_X509_BADCERT_FUTURE;
 assert(catalog16(1)==1&&W->catalog_retries16==1&&W->ntp_ms16==30&&W->catalog_ms16==46);
 assert(W->catalog_steps16==7&&W->dns_ms16==2&&W->tcp_ms16==4&&W->tls_ms16==6);
 reset(0);tls_flags=MBEDTLS_X509_BADCERT_EXPIRED;
 assert(catalog16(1)<0&&attempts==1&&W->ntp_status==3&&W->catalog_ms16==4556);
 reset(3);tls_flags=MBEDTLS_X509_BADCERT_EXPIRED|2;
 assert(catalog16(1)<0&&attempts==1&&W->catalog_ms16==6&&!W->ntp_ms16);
 reset(0);dns_err=1;retries14=4;
 assert(catalog16(0)<0&&W->catalog_retries16==4&&W->catalog_steps16==1&&!W->dns_ms16);
 reset(0);custom14=1;W->fallback_github=1;tls_flags=2;
 assert(catalog16(0)==1&&W->used_fallback&&W->catalog_retries16==1&&W->catalog_ms16==16);
 meta=0;fetch();assert(W->tls_ms16==6&&W->catalog_retries16==1);
 reset(3);assert(catalog16(1)==1);meta=0;attempts=0;W->total=100;
 tls_flags=MBEDTLS_X509_BADCERT_EXPIRED;
 assert(download_one12()==1&&attempts==2&&W->ntp_status==2&&!cached_clock16);
 attempts=0;retries14=4;
 assert(download_one12()<0&&attempts==1&&W->ntp_ms16==30);
 reset(0);W->result=WIFI_E_JOIN;retries14=4;W->total=100;W->committed=W->count=77;
 assert(catalog16(1)<0&&download_one12()<0&&attempts==0&&W->committed==77);
 return 0;
}
"""
with TemporaryDirectory() as tmp:
    exe = Path(tmp) / "ntp16"
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Werror", "-O1", "-fsanitize=undefined",
                    "-fno-sanitize-recover=undefined", "-I", str(root), "-x", "c", "-", "-o", str(exe)],
                   input=test, text=True, check=True)
    subprocess.run([str(exe)], check=True)
print("RTC freshness, SNTP rounds, prefetch, catalog timing and retry simulation passed.")
