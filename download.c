#include <time.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include "hw/wifi_mbox.h"
#include "roots.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "net.h"
#include "lwip/init.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include "lwip/timeouts.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/sha256.h"

#define W ((wifi_mbox_t*)WIFI_MBOX_ADDR)
#define REQUIRE(c) do{if(!(c)){W->errline=__LINE__;return -1;}}while(0)
extern void radio_poll(void);
extern int radio_send(const unsigned char*,uint16_t,const unsigned char*,uint32_t);
static struct netif nic;
static uint32_t base,activity,random_state,deadline12;
static int failed;
static unsigned connect_ms14, retries14, package14;
static int custom14;

static unsigned generation;
static int ready;
static unsigned char mac[6];
static uint32_t timer(void){return *(volatile uint32_t*)0x60005010;}
u32_t sys_now(void){return (timer()-base)/1000;}
time_t time(time_t*t){time_t z=W->epoch+sys_now()/1000;if(t)*t=z;return z;}
uint32_t platform_rand(void){random_state^=random_state<<13;random_state^=random_state>>17;random_state^=random_state<<5;return random_state;}
static void pump(void){
 radio_poll();
 if(W->result==WIFI_E_JOIN){failed=1;return;}
 sys_check_timeouts();
 W->elapsed=sys_now();
 if((W->ntp_status!=1 && sys_now()-activity>(W->phase<5?connect_ms14:45000u))||sys_now()>deadline12)failed=1;
}
void download_rx(const unsigned char*b,uint32_t n){
 if(!ready||n<14||n>1514)return;
 struct pbuf*q=pbuf_alloc(PBUF_RAW,n,PBUF_POOL);
 if(q&&(pbuf_take(q,b,n)!=ERR_OK||ethernet_input(q,&nic)!=ERR_OK))pbuf_free(q);
}
static err_t output(struct netif*n,struct pbuf*p){
 uint8_t b[1514]; REQUIRE(p->tot_len<=sizeof b && p->tot_len>=14);
 pbuf_copy_partial(p,b,p->tot_len,0);
 return radio_send(b,b[12]*256+b[13],b+14,p->tot_len-14)?ERR_MEM:ERR_OK;
}
static err_t setup(struct netif*n){
 n->output=etharp_output;n->linkoutput=output;n->mtu=1500;
 n->flags=NETIF_FLAG_ETHARP|NETIF_FLAG_BROADCAST|NETIF_FLAG_LINK_UP;
 n->hwaddr_len=6;memcpy(n->hwaddr,mac,6);return ERR_OK;
}

static ip_addr_t dest;
static int resolved,connected,closed;
static struct tcp_pcb*pcb;
static struct pbuf*pending;
static int offset;
static void found(const char*h,const ip_addr_t*a,void*p){if((uintptr_t)p!=generation)return;if(!a){failed=1;return;}dest=*a;resolved=1;}
static err_t up(void*p,struct tcp_pcb*t,err_t e){connected=1;return ERR_OK;}
static void lost(void*p,err_t e){failed=1;pcb=NULL;}
static err_t input(void*p,struct tcp_pcb*t,struct pbuf*b,err_t e){
 if(!b){closed=1;return ERR_OK;}
 if(pending)pbuf_cat(pending,b);else pending=b;
 return ERR_OK;
}
static int sendtls(void*p,const unsigned char*b,size_t n){
 while(!failed&&!tcp_sndbuf(pcb)){pump();} REQUIRE(!failed);
 if(n>tcp_sndbuf(pcb))n=tcp_sndbuf(pcb);
 REQUIRE(tcp_write(pcb,b,n,TCP_WRITE_FLAG_COPY)==ERR_OK);
 tcp_output(pcb);return n;
}
static int readtls(void*p,unsigned char*b,size_t n){
 while(!failed&&!closed&&!pending){pump();} REQUIRE(!failed);
 if(!pending)return 0;
 int k=pbuf_copy_partial(pending,b,n,offset);
 offset+=k;
 while(pending && offset>=pending->len){
  offset-=pending->len;
  struct pbuf *old=pending;pending=old->next;old->next=NULL;pbuf_free(old);
 }
 tcp_recved(pcb,k);return k;
}
static mbedtls_ssl_config conf;
static mbedtls_x509_crt ca;

static mbedtls_ctr_drbg_context rng;
static char url[8192];
static int seed_rng(void*ctx,unsigned char*b,size_t n){
 if(n>48)return -1;
 memcpy(b,W->seed,n);memset(W->seed,0,48);return 0;
}
static char* field(char*h,const char*key){
 for(char*l=strstr(h,"\r\n");l;l=strstr(l+2,"\r\n")){
  char*z=l+2;unsigned i=0;
  while(key[i]&&z[i]&&(z[i]|32)==(key[i]|32))i++;
  if(!key[i]&&z[i]==':'){z+=i+1;while(*z==' ')z++;return z;}
 }return NULL;
}

#define TOTAL W->total
static mbedtls_ssl_context session;

static void number(char *s,unsigned n){
 char rev[11];int i=0;
 do{rev[i++]=(char)('0'+n%10);n/=10;}while(n);
 while(i)*s++=rev[--i];
 *s=0;
}
/* The configured prefix is not an arbitrary URL template. Only the fixed
 * catalog name or decimal versions from a signed catalog can follow it. */
static int alnum14(char c){
 return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}
static int safe_prefix14(const char *s){
 unsigned len=0;
 while(len<sizeof W->source_url&&s[len])len++;
 if(len==sizeof W->source_url||len<12||s[len-1]!='/'||strncmp(s,"https://",8))return 0;
 if(!strcmp(s,"https://1.15.230.234/nxboot/"))return 1;
 const char *p=s+8,*start=p;
 unsigned dots=0;
 int alpha=0;
 for(;*p!='/';p++){
  if(*p=='.'){
   if(p==start||p[-1]=='-')return 0;
   dots++;start=p+1;alpha=0;
  }else{
   if(p-start>=63||(!alnum14(*p)&&(*p!='-'||p==start)))return 0;
   if((*p|32)>='a'&&(*p|32)<='z')alpha=1;
  }
 }
 if(!dots||!alpha||p==start||p[-1]=='-')return 0;
 start=++p;
 for(;*p;p++){
  if(*p=='/'){
   if(p==start||(p-start==1&&start[0]=='.')||(p-start==2&&!memcmp(start,"..",2)))return 0;
   start=p+1;
  }else if(!alnum14(*p)&&*p!='.'&&*p!='_'&&*p!='-'&&*p!='~')return 0;
 }
 return 1;
}
static int safe_token14(const char *s){
 for(unsigned i=0;i<sizeof W->source_token;i++){
  char c=s[i];
  if(!c)return 1;
  if(!alnum14(c)&&c!='-'&&c!='.'&&c!='_'&&c!='~'&&c!='+'&&c!='/'&&c!='=')return 0;
 }
 return 0;
}
static int suffix14(const char *host,const char *domain){
 size_t n=strlen(host),k=strlen(domain);
 if(n<k||(n>k&&host[n-k-1]!='.'))return 0;
 for(size_t i=0;i<k;i++)if((host[n-k+i]|32)!=domain[i])return 0;
 return 1;
}
static void wipe14(char *p,unsigned n){
 volatile char *v=p;
 while(n--)*v++=0;
}
static int official14(void){
 if(!custom14||W->component==WIFI_TEST_SOURCE||!W->fallback_github)return 0;
 custom14=0;W->used_fallback=1;
 return 1;
}
static void asset_url14(void){
 static const char *const dirs[]={"atmosphere/","hekate/","nxboot/"};
 static const char *const names[]={"/atmosphere.zip","/hekate.zip","/gui.zip"};
 /* select12 checks the slot, the prefix is <=191 bytes, entire URL <256. */
 strcpy(url,W->source_url);
 strcat(url,dirs[package14]);
 for(int shift=24;shift>=8;shift-=8){
  if(shift!=24)strcat(url,".");
  number(url+strlen(url),(W->version>>shift)&255u);
 }
 strcat(url,names[package14]);
}
#define ZIP_MAX WIFI_ZIP_SLOT
static char origin[512];
static int meta;
static char json[5121];
#include "hw/gui/cat10.h"
static int hexval(char c){
 if(c>='0'&&c<='9')return c-'0';
 return c>='a'&&c<='f'?c-'a'+10:-1;
}
static int body_read(char*p,unsigned n){
 while(n){int k=mbedtls_ssl_read(&session,(unsigned char*)p,n);if(k<=0||failed)return 0;p+=k;n-=k;}
 return 1;
}
static int select12(const unsigned char *p,unsigned i){
 REQUIRE(i<3);
 package14=i;
 p+=16+296*i;
 W->version=cat32(p);W->total=cat32(p+4);
 REQUIRE(W->version&&W->total>=65536&&W->total<=ZIP_MAX&&p[295]==0);
 const char*base=i==0?"https://github.com/Atmosphere-NX/Atmosphere/releases/download/":
  i==1?"https://github.com/easyworld/hekate/releases/download/":"https://github.com/easyworld/NXBoot/releases/download/";
 REQUIRE(!memcmp(p+40,base,strlen(base)));
 if(i==1){
  const char *asset=(const char*)p+40;
  REQUIRE(!strcmp(asset+strlen(asset)-7,"_sc.zip"));
 }
 for(const unsigned char *q=p+40;*q;q++)REQUIRE(*q>32&&*q<127&&*q!='#'&&*q!='\\');
 memcpy((void*)W->digest,p+8,32);
 strcpy(origin,(const char*)p+40);
 return 1;
}
/* A server may stream without Content-Length. Only one framing is
 * accepted and the signed size is always a hard upper bound. */
static int end_line14(void){
 char b[2];
 return body_read(b,2)&&b[0]=='\r'&&b[1]=='\n';
}
static int chunk14(unsigned max){
 unsigned n=0;char c;
 for(int i=0;i<=8;i++){
  REQUIRE(body_read(&c,1));
  if(c=='\r'){
   REQUIRE(i&&body_read(&c,1)&&c=='\n');
   return n;
  }
  int x=hexval(c>='A'&&c<='F'?c+32:c);
  REQUIRE(x>=0);
  n=n*16+x;
  REQUIRE(n<=max);
 }
 return -1;
}
static int metadata(char*h){
 REQUIRE(W->http==200&&!field(h,"content-encoding"));
 char *cl=field(h,"content-length"),*te=field(h,"transfer-encoding");
 unsigned n=0;
 if(te){
  REQUIRE(!cl&&!strncmp(te,"chunked\r\n",9));
  for(;;){
   int len=chunk14(sizeof json-1-n);
   REQUIRE(len>=0);
   if(!len){REQUIRE(end_line14());break;}
   REQUIRE(body_read(json+n,len)&&end_line14());n+=len;
  }
 }else{
  REQUIRE(cl);while(*cl>='0'&&*cl<='9'){n=n*10+*cl++-'0';REQUIRE(n<sizeof json);}
  REQUIRE(n&&!strncmp(cl,"\r\n",2)&&body_read(json,n));
 }

 unsigned char*p=(unsigned char*)json;
 unsigned serial=valid10(p,n);
 REQUIRE(serial&&serial>=W->floor10);
 /* Authenticate the embedded rules independently, including on a test.
  * Publish the new catalog to the BPMP only once all slots passed checks. */
 unsigned db=n-968;
 REQUIRE(db<=4096&&cat32(p+908)&&!crypto_ed25519_check(p+904+db-64,publisher9,p+904,db-64));
 for(unsigned i=0;i<3;i++)REQUIRE(select12(p,i)==1);
 if(W->component==2||W->component==WIFI_TEST_SOURCE){
  W->total=W->count=db;
  W->version=cat32(p+908);
 }else if(W->component!=WIFI_BATCH){
  REQUIRE(W->component<=3);
  REQUIRE(select12(p,W->component==3?2:W->component)==1);
 }
 W->verified_us16=timer();
 memcpy((void*)W->catalog,p,n);W->catlen=n;
 return 1;
}
static int response(char *hdr,unsigned from){
 char *te=field(hdr,"transfer-encoding");
 char *cl=field(hdr,"content-length"),*cr=field(hdr,"content-range");
 if(field(hdr,"content-encoding")||from>=TOTAL)return -1;
 if(te?(cl||strncmp(te,"chunked\r\n",9)):!cl)return -1;
 char full[16];number(full,TOTAL);strcat(full,"\r\n");
 if(!strncmp(hdr,"HTTP/1.1 200 ",13))return !cr&&(te||!strncmp(cl,full,strlen(full)))?0:-1;
 if(!from||strncmp(hdr,"HTTP/1.1 206 ",13)||!cr)return -1;
 char expected_range[64]="bytes ",len[16];
 number(expected_range+6,from);strcat(expected_range,"-");number(len,TOTAL-1);strcat(expected_range,len);strcat(expected_range,"/");strcat(expected_range,full);
 number(len,TOTAL-from);strcat(len,"\r\n");
 return !strncmp(cr,expected_range,strlen(expected_range))&&(te||!strncmp(cl,len,strlen(len)))?1:-1;
}
static void release_connection(void){
 mbedtls_ssl_free(&session);
 if(pcb){tcp_err(pcb,NULL);tcp_recv(pcb,NULL);tcp_abort(pcb);pcb=NULL;}
 if(pending){pbuf_free(pending);pending=NULL;}
 offset=0;
}
/* Path + host come from url[8192]; fixed headers and token occupy <512 B. */
static unsigned request14(char req[9000],const char *host,const char *path){
 strcpy(req,"GET /");strcat(req,path);strcat(req," HTTP/1.1\r\nHost: ");strcat(req,host);
 strcat(req,"\r\nUser-Agent: NXBoot\r\nAccept-Encoding: identity\r\nConnection: close\r\n");
 if(custom14&&W->source_token[0]){
  strcat(req,"Authorization: Bearer ");strcat(req,W->source_token);strcat(req,"\r\n");
 }
 unsigned from=W->count;
 if(!meta && from && (W->site==2||custom14)){
  char start[16];number(start,from);
  strcat(req,"Range: bytes=");strcat(req,start);strcat(req,"-\r\n");
 }
 strcat(req,"\r\n");
 return from;
}
/* Cumulative blocking time of catalog attempts only. A prefetched DNS
 * answer can therefore take zero ms. Preserve the failed phase for the UI. */
static uint32_t phase_start16;
static void catalog_phase16(unsigned next){
 if(meta){
  uint32_t now=sys_now(),span=now-phase_start16;
  if(next>=1 && next<=3)W->catalog_steps16|=1u<<(next-1);
  if(next!=1){
   if(W->phase==1)W->dns_ms16+=span;
   if(W->phase==2)W->tcp_ms16+=span;
   if(W->phase==3)W->tls_ms16+=span;
  }
  phase_start16=now;
 }
 if(next)W->phase=next;
}
static int fetch(void){
 activity=sys_now();W->http=0;
 mbedtls_ssl_init(&session);
 W->phase=0;
 REQUIRE(!strncmp(url,"https://",8));
 if(custom14)REQUIRE(!strncmp(url,W->source_url,strlen(W->source_url)));
 char *host=url+8,*path=strchr(host,'/');REQUIRE(path);*path++=0;
 if(custom14){
  W->site=3;
  if(W->source_token[0])REQUIRE(!suffix14(host,"github.com")&&!suffix14(host,"githubusercontent.com"));
 }else if(meta){
  REQUIRE(!strcmp(host,"raw.githubusercontent.com"));
  W->site=2;
 }else{
  REQUIRE(!strcmp(host,"github.com")||!strcmp(host,"release-assets.githubusercontent.com"));
  W->site=!strcmp(host,"github.com")?1:2;
 }
 W->tls_error=0;W->verify=0;
 resolved=connected=closed=offset=0;pending=NULL;
 catalog_phase16(1);
 err_t r=dns_gethostbyname(host,&dest,found,(void*)(uintptr_t)++generation);
 REQUIRE(r==ERR_OK||r==ERR_INPROGRESS);
 while(!failed&&r!=ERR_OK&&!resolved)pump();
 REQUIRE(!failed);catalog_phase16(2);
 pcb=tcp_new();REQUIRE(pcb);tcp_recv(pcb,input);tcp_err(pcb,lost);
 REQUIRE(tcp_connect(pcb,&dest,443,up)==ERR_OK);
 while(!failed&&!connected)pump();
 REQUIRE(!failed);catalog_phase16(3);

 REQUIRE(!mbedtls_ssl_setup(&session,&conf));
 REQUIRE(!mbedtls_ssl_set_hostname(&session,host));
 mbedtls_ssl_set_bio(&session,NULL,sendtls,readtls,NULL);
 int ret=mbedtls_ssl_handshake(&session);
 W->tls_error=-ret; W->verify=mbedtls_ssl_get_verify_result(&session);
 REQUIRE(!ret&&!mbedtls_ssl_get_verify_result(&session));
 catalog_phase16(4);
 static char req[9000];
 unsigned from=request14(req,host,path);
 int n=strlen(req),sent=0;
 while(sent<n){
  int k=mbedtls_ssl_write(&session,(unsigned char*)req+sent,n-sent);
  if(k<=0)break;
  sent+=k;
 }
 wipe14(req,n);
 REQUIRE(sent==n);
 static char hdr[32768];int h=0;
 while(h<4||memcmp(hdr+h-4,"\r\n\r\n",4)){
  REQUIRE((unsigned)h<sizeof hdr-1 && mbedtls_ssl_read(&session,(unsigned char*)hdr+h,1)==1);h++;
 }
 hdr[h]=0;
 if(h>=13&&!strncmp(hdr,"HTTP/1.1 ",9)&&hdr[9]>='1'&&hdr[9]<='5'&&hdr[10]>='0'&&hdr[10]<='9'&&hdr[11]>='0'&&hdr[11]<='9')
  W->http=(hdr[9]-'0')*100+(hdr[10]-'0')*10+hdr[11]-'0';
 if(meta)return metadata(hdr);
 int redirect=!strncmp(hdr,"HTTP/1.1 302 ",13);
 if(redirect){
  /* Never replay a custom request (especially a bearer token) on redirect. */
  REQUIRE(!custom14);
  char *loc=field(hdr,"location");REQUIRE(loc);
  size_t len=strcspn(loc,"\r\n");REQUIRE(len<sizeof url && !strncmp(loc,"https://",8));
  for(size_t i=0;i<len;i++)REQUIRE(loc[i]>32&&loc[i]<127&&loc[i]!='#'&&loc[i]!='\\');
  memcpy(url,loc,len);url[len]=0;
 }else{
  int partial=response(hdr,from);
  REQUIRE(partial>=0);
  if(partial)W->resumed=from;
  else if(from){W->restart=1;W->resumed=0;}
  W->phase=5;
  unsigned last=sys_now(),prior=partial?from:0; W->speed=0;
  unsigned char *buf=WIFI_ZIP(W->active12),digest[32];
  unsigned count=partial?from:0;
  int chunked=field(hdr,"transfer-encoding")!=NULL;
  unsigned remaining=0;
  while(count<TOTAL){
   unsigned char chunk[4096];
   size_t limit=sizeof chunk;
   if(chunked){
    if(!remaining){
     int n=chunk14(TOTAL-count);
     REQUIRE(n>0);remaining=n;
    }
    if(remaining<limit)limit=remaining;
   }
   int k=mbedtls_ssl_read(&session,chunk,limit);
   REQUIRE(k>0&&count+(unsigned)k<=TOTAL);
   if(chunked){
    remaining-=k;
    if(!remaining)REQUIRE(end_line14());
   }
   // A full response must match the saved prefix before it can extend it.
   unsigned skip=count<from?from-count:0;
   if(skip>(unsigned)k)skip=k;
   if(skip&&memcmp(buf+count,chunk,skip)){W->invalid=1;REQUIRE(0);}
   if(skip<(unsigned)k)memcpy(buf+count+skip,chunk+skip,k-skip);
   count+=k;
   unsigned dt=sys_now()-last;
   if(dt>=1000){W->speed=(count-prior)/1024*1000/dt;prior=count;last=sys_now();}
   if(count>W->count){
    for(unsigned i=W->count&~63u;i<count;i+=64)__asm__ volatile("dc cvac, %0"::"r"(buf+i):"memory");
    __asm__ volatile("dsb sy":::"memory");
    W->count=count;
    W->committed=count;
    if(W->component==WIFI_BATCH)W->file12[W->active12].committed=count;
   }
   activity=sys_now();
   if(count<TOTAL){
    pump();REQUIRE(!failed);
   }
  }
  if(chunked)REQUIRE(!remaining&&chunk14(0)==0&&end_line14());
  W->phase=6;
  REQUIRE(!mbedtls_sha256(buf,TOTAL,digest,0));
  if(memcmp(digest,(const void*)W->digest,32)){W->invalid=1;REQUIRE(0);}
 }
 return redirect?0:1;
}
#include "lwip/udp.h"
/* Prime only lwIP's per-session cache. An unfinished query is shared by
 * fetch(); a late callback cannot modify its state or its destination. */
static void prefetched16(const char*h,const ip_addr_t*a,void*ctx){}
static void prefetch_catalog16(void){
 char host[sizeof W->source_url];
 if(custom14){
  /* The configured prefix was validated before creating the interface. */
  const char *name=W->source_url+8,*end=strchr(name,'/');
  if(!end||end==name||(size_t)(end-name)>=sizeof host)return;
  memcpy(host,name,end-name);host[end-name]=0;
  if(W->source_token[0]&&(suffix14(host,"github.com")||suffix14(host,"githubusercontent.com")))return;
 }else strcpy(host,"raw.githubusercontent.com");
 ip_addr_t ignored;
 (void)dns_gethostbyname(host,&ignored,prefetched16,NULL);
}

/* DNS callbacks may outlive a round, including a short cached-clock round. */
static const char *const servers[]={
 "ntp.aliyun.com","ntp.tencent.com","time.cloudflare.com","ntp.ntsc.ac.cn",
 "time.windows.com","pool.ntp.org","time.google.com"
};
#define NSERV (sizeof servers/sizeof servers[0])
static const uint16_t start_ms16[NSERV]={0,0,250,650,1150,1800,2550};
static uintptr_t ntp_round16;
typedef struct {
 ip_addr_t addr;
 unsigned char cookie[8];
 uint32_t start, sent, epoch;
 int state; /* 1 resolving, 2 resolved, 3 awaiting reply, 4 valid */
} sample;
static sample samples[NSERV];
static void ntp_dns(const char *host,const ip_addr_t*a,void*ctx){
 uintptr_t id=(uintptr_t)ctx;
 if(id/NSERV!=ntp_round16)return;
 sample *v=&samples[id%NSERV];
 if(v->state!=1)return;
 if(!a){v->state=0;return;}
 v->addr=*a;v->state=2;
}
static uint32_t be32(const unsigned char *b){
 return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|(b[2]<<8)|b[3];
}
static void ntp_rx(void*ctx,struct udp_pcb*u,struct pbuf*p,const ip_addr_t*a,u16_t port){
 unsigned char b[48];
 int valid=port==123 && p->tot_len>=48 && pbuf_copy_partial(p,b,48,0)==48;
 if(valid && (b[0]>>6)!=3 && (b[0]&7)==4 && ((b[0]>>3)&7)>=3 &&
    ((b[0]>>3)&7)<=4 && b[1]>=1 && b[1]<=15){
  uint32_t now=sys_now();
  for(unsigned i=0;i<NSERV;i++){
   sample *v=&samples[i];
   if(v->state!=3||!ip_addr_cmp(&v->addr,a)||memcmp(v->cookie,b+24,8)||
      now-v->start>2000)continue;
   // Unsigned subtraction also handles the 2036 NTP era rollover.
   uint32_t stamp=be32(b+40)-2208988800u;
   if(stamp<1735689600u||stamp>=4102444800u||!be32(b+40))break;
   uint32_t adjust=(be32(b+44)>>16)*1000u/65536u+(now-v->sent)/2u;
   v->epoch=stamp+adjust/1000u-now/1000u;
   v->state=4;W->ntp_votes++;
   break;
  }
 }
 pbuf_free(p);
}
/* Return 1 only when the short budget expired and the cached UTC was used. */
static int ntp_sync(int recent){
 int cached=0;
 ntp_round16++;
 W->ntp_votes=W->ntp_peer=W->ntp_index=0;
 W->ntp_status=1;
 uint32_t begin=sys_now();
 struct udp_pcb*u=udp_new();
 if(!u||udp_bind(u,IP_ADDR_ANY,0)!=ERR_OK)goto end;
 udp_recv(u,ntp_rx,NULL);
 unsigned next=0;
 while(!failed && sys_now()-begin<8000){
  uint32_t now=sys_now();
  while(next<NSERV && now-begin>=start_ms16[next]){
   sample*v=&samples[next];W->ntp_index=next+1;
   v->state=1;v->start=now;
   err_t e=dns_gethostbyname(servers[next],&v->addr,ntp_dns,(void*)(ntp_round16*NSERV+next));
   if(e!=ERR_INPROGRESS)v->state=e==ERR_OK?2:0;
   next++;
  }
  int pending=0;
  for(unsigned i=0;i<next;i++){
   sample*v=&samples[i];
   if(v->state!=4 && now-v->start>=2000)v->state=0;
   if(v->state==2){
    v->state=0;
    if(ip_addr_isany(&v->addr)||ip_addr_ismulticast(&v->addr)||ip_addr_isbroadcast(&v->addr,&nic))continue;
    unsigned char req[48]={0x23};
    if(mbedtls_ctr_drbg_random(&rng,v->cookie,8))continue;
    memcpy(req+40,v->cookie,8);
    struct pbuf*p=pbuf_alloc(PBUF_TRANSPORT,48,PBUF_RAM);
    if(!p)continue;
    v->state=3;v->sent=now;
    if(pbuf_take(p,req,48)!=ERR_OK||udp_sendto(u,p,&v->addr,123)!=ERR_OK)v->state=0;
    pbuf_free(p);
   }
   if(v->state!=4){pending|=v->state;continue;}
   uint32_t skew=v->epoch>W->epoch?v->epoch-W->epoch:W->epoch-v->epoch;
   if(skew>30)recent=0;
   for(unsigned j=0;j<i;j++){
    sample *w=&samples[j];
    if(w->state!=4||ip_addr_cmp(&w->addr,&v->addr))continue;
    uint32_t delta=w->epoch>v->epoch?w->epoch-v->epoch:v->epoch-w->epoch;
    if(delta>5){recent=0;continue;}
    W->epoch=v->epoch;
    W->ntp_index=i+1;W->ntp_peer=j+1;W->ntp_status=2;
    goto end;
   }
  }
  if(recent && now-begin>=600){cached=1;break;}
  if(!pending && next==NSERV)break;
  pump();
 }
end:
 if(u)udp_remove(u);
 for(unsigned i=0;i<NSERV;i++)samples[i].state=0;
 if(W->ntp_status!=2)W->ntp_status=3;
 activity=sys_now();
 W->ntp_ms16+=activity-begin;
 return cached;
}

/* A short SNTP round may have used cached UTC. A date-only failure on
 * any host permits one full round per session and a new verified handshake. */
static int cached_clock16;
static int refresh_clock16(void){
 unsigned dates=MBEDTLS_X509_BADCERT_EXPIRED|MBEDTLS_X509_BADCERT_FUTURE;
 if(!cached_clock16||W->phase!=3||!W->verify||(W->verify&~dates)||
    W->result==WIFI_E_JOIN||sys_now()>=deadline12)return 0;
 cached_clock16=0;failed=0;
 ntp_sync(0);
 return W->ntp_status==2;
}
static int transfer(void){
 W->speed=0;W->errline=0;failed=0;W->restart=0;
 if(custom14)asset_url14();else strcpy(url,origin);
 for(int hop=0;hop<3;hop++){
  int k=fetch();
  release_connection();generation++;
  if(k!=0)return k==1;
 }
 return 0;
}
static void reset12(void){
 if(W->component!=WIFI_BATCH)return;
 W->file12[W->active12].committed=0;
 W->file12[W->active12].resets++;
}
static int download_one12(void){
 if(W->count&&(W->count>=TOTAL||memcmp((const void*)W->previous,(const void*)W->digest,32))){
  W->committed=W->count=0;W->resets++;reset12();
 }

 if(W->component!=WIFI_BATCH&&W->install&&(W->installed>W->version||(W->install==1&&W->installed==W->version))){W->release=5;W->errline=0;return -1;}
 REQUIRE(W->count<TOTAL);
 /* Changing source is always allowed once, even with zero retries. A
  * verified prefix identity permits Range across both sources. The complete
  * archive is always checked against its signed digest before returning. */
 int mixed=0;
 for(unsigned attempt=0;;){
  W->retries=attempt;
  if(attempt){
   uint32_t begin=sys_now(),delay=1000u<<(attempt-1);
   while(sys_now()-begin<delay && sys_now()<deadline12 && W->result!=WIFI_E_JOIN){
    uint32_t used=sys_now()-begin;
    W->wait_s=used<delay?(delay-used+999)/1000:0;
    pump();
   }
  }
  W->wait_s=0;
  if(sys_now()>=deadline12||W->result==WIFI_E_JOIN)break;
  if(transfer())return 1;
  if(refresh_clock16())continue;
  if(W->result==WIFI_E_JOIN)break;
  int corrupt=W->invalid||W->count>=TOTAL;
  if(corrupt){
   W->committed=W->count=W->resumed=0;W->resets++;reset12();
   W->invalid=1;
  }
  if(official14()){
   mixed=W->count!=0;
  }else if(mixed&&corrupt){
   /* A custom prefix cannot poison an otherwise usable GitHub fallback. */
   mixed=0;
  }else if(attempt==retries14||(W->phase==3&&W->verify&&W->verify!=~0u))break;
  else attempt++;
  W->invalid=0;
 }
 return -1;
}

/* Association, lease, clock, entropy and CA context belong to the whole
 * session. Each URL gets a fresh TLS connection, timeout and retry budget. */
static int batch12(void){
 const unsigned char *p=(const unsigned char*)W->catalog;
 unsigned mask=0;
 for(unsigned i=0;i<3;i++){
  REQUIRE(select12(p,i)==1);
  unsigned here=W->file12[i].installed;
  if(here && here<W->version)mask|=1u<<i;
 }
 W->want12=mask;
 for(unsigned i=0;i<3;i++){
  if(!(mask&(1u<<i)))continue;
  REQUIRE(select12(p,i)==1);
  W->retries=W->resumed=W->wait_s=W->restart=W->resets=W->invalid=W->speed=0;
  W->committed=W->count=W->file12[i].prefix;
  memcpy((void*)W->previous,(const void*)W->file12[i].previous,32);
  W->active12=i;
  deadline12=sys_now()+600000u;
  if(download_one12()!=1){
   W->file12[i].invalid=W->invalid;
   return -1;
  }
  W->done12|=1u<<i;
 }
 W->errline=0;
 return 1;
}
static int catalog16(int cached){
 cached_clock16=cached;
 meta=3;
 unsigned calls=0;
 uint32_t begin=sys_now();
 for(unsigned k=0;k<=retries14&&sys_now()<deadline12&&W->result!=WIFI_E_JOIN;){
  if(custom14){strcpy(url,W->source_url);strcat(url,"catalog.bin");}
  else strcpy(url,"https://raw.githubusercontent.com/easyworld/NXBoot-Database/main/catalog-sc.bin");
  failed=0;W->errline=0;
  W->catalog_retries16=calls++;
  int status=fetch();
  catalog_phase16(0);
  W->catalog_ms16=sys_now()-begin;
  release_connection();generation++;
  if(status==1)return 1;
  if(refresh_clock16())continue;
  if(W->result==WIFI_E_JOIN)break;
  if(official14())continue;
  if(W->http||W->verify)break;
  k++;
 }
 W->catalog_ms16=sys_now()-begin;
 return -1;
}
static int run(net_t*lease){
 base=timer();activity=0;deadline12=600000u;
 W->used_fallback=0;W->catlen=0;W->verified_us16=0;
 W->ntp_ms16=W->dns_ms16=W->tcp_ms16=W->tls_ms16=0;
 W->catalog_ms16=W->catalog_retries16=W->catalog_steps16=0;
 custom14=W->source_url[0]!=0;
 connect_ms14=15000u;
 retries14=W->retry_count>4?4:W->retry_count;
 if(custom14&&(!safe_prefix14(W->source_url)||!safe_token14(W->source_token))){
  W->release=4;
  REQUIRE(official14());
 }
 memcpy(mac,W->mac,6);memcpy(&random_state,W->seed,4);random_state|=1;
 lwip_init();
 ip4_addr_t ip={lwip_htonl(lease->ip)},mask={lwip_htonl(lease->mask)},gw={lwip_htonl(lease->gw)},dns={lwip_htonl(lease->dns)};
 REQUIRE(netif_add(&nic,&ip,&mask,&gw,NULL,setup,ethernet_input));
 netif_set_default(&nic);netif_set_up(&nic);dns_setserver(0,&dns);ready=1;
 mbedtls_memory_buffer_alloc_init((unsigned char*)0xA0600000,0x200000);
 mbedtls_ctr_drbg_init(&rng);
 REQUIRE(!mbedtls_ctr_drbg_seed(&rng,seed_rng,NULL,NULL,0));
 int cached=0;
 if(!W->ntp_disabled){
  prefetch_catalog16();
  cached=ntp_sync(W->recent_time16==1);
 }else W->ntp_status=3;
 REQUIRE(W->result!=WIFI_E_JOIN);
 if(W->connect_timeout>=3&&W->connect_timeout<=30)connect_ms14=W->connect_timeout*1000u;
 mbedtls_x509_crt_init(&ca);
 REQUIRE(mbedtls_x509_crt_parse(&ca,(unsigned char*)roots,sizeof roots)>=0);
 mbedtls_ssl_config_init(&conf);
 REQUIRE(!mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT));
 mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED);
 mbedtls_ssl_conf_ca_chain(&conf,&ca,NULL);
 mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&rng);
 W->release=1;

 if(catalog16(cached)!=1){W->release=4;return -1;}
 W->release=2;meta=0;
 if(W->component==2||W->component==WIFI_TEST_SOURCE)return 1;
 deadline12=sys_now()+600000u;
 if(W->component==WIFI_BATCH)return batch12();
 return download_one12();
}
int download(net_t*lease){
 int ok=run(lease)==1;
 wipe14(W->source_token,sizeof W->source_token);
 W->elapsed=sys_now();
 return ok;
}
// Mbed TLS replaces these defaults with its bounded allocator before first use.
void *calloc(size_t n,size_t size){(void)n;(void)size;return NULL;}
void free(void*p){(void)p;}
struct tm *gmtime(const time_t*t){static struct tm tm;return gmtime_r(t,&tm);}
void _exit(int n){W->errline=900+n;for(;;)__asm__ volatile("wfe");}
void exit(int n){_exit(n);}
void *memmove(void*d,const void*s,size_t n){
 unsigned char *a=d;const unsigned char*b=s;
 if((uintptr_t)a<(uintptr_t)b)return memcpy(d,s,n);
 while(n){--n;a[n]=b[n];}return d;
}
