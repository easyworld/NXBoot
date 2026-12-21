#ifdef SIM
#include "sim.h"
#else
#include "gui.h"
#include <storage/sd.h>
#endif
#include "monocypher-ed25519.h"
#include "cat10.h"
#define MAXDB 4096
static unsigned char active9[MAXDB],candidate9[MAXDB];
static const char *paths9[]={"nxboot/compat.db","nxboot/cacheA.db","nxboot/cacheB.db","nxwifi/compat.db","nxwifi/cacheA.db","nxwifi/cacheB.db"};
static int source9;
static unsigned get9(const unsigned char*p){return p[0]|p[1]<<8|p[2]<<16|(unsigned)p[3]<<24;}
unsigned revision9(void){return get9(active9+4);}
static int verify9(const unsigned char*b,unsigned n){
 if(n<112||n>MAXDB||memcmp(b,"NXD1",4)||get9(b+8)>96||get9(b+12)>128||!get9(b+8)||!get9(b+12)||
   n!=80+16*(get9(b+8)+get9(b+12))||crypto_ed25519_check(b+n-64,publisher9,b,n-64))return 0;
 for(unsigned i=16;i<n-64;i+=16){
  if(!get9(b+i+8)||get9(b+i+8)>get9(b+i+12))return 0;
  if(i<16+16*get9(b+8)){for(int j=0;j<8;j++)if(b[i+j]<'0'||b[i+j]>'9')return 0;}
  else if(get9(b+i)>1||!get9(b+i+4))return 0;
  for(unsigned j=16;j<i;j+=16)if(!memcmp(b+i,b+j,8))return 0;
 }
 return 1;
}
static unsigned disk9(const char*p){
 FIL f;UINT n=0;if(f_open(&f,p,FA_READ)!=FR_OK)return 0;
 unsigned len=f_size(&f);int ok=f_size(&f)<=MAXDB&&f_read(&f,candidate9,len,&n)==FR_OK&&n==len;
 return f_close(&f)==FR_OK&&ok&&verify9(candidate9,n)?n:0;
}
static int preview23;
void db_load9(void){
 if(preview23)return;
 memcpy(active9,fallback9,sizeof fallback9);source9=-1;
 for(unsigned i=0;i<sizeof paths9/sizeof paths9[0];i++){
  unsigned n=disk9(paths9[i]);
  if(n&&get9(candidate9+4)>revision9()){memcpy(active9,candidate9,n);source9=i;}
 }
}
/* Preview a newer signed DB for the compatibility pass. Do not overwrite a
 * disk cache until all components have a rollback slot. refresh12() needs
 * the preview while probing BOOT0. End the preview on every exit. */
int db_signed23(const unsigned char *b,unsigned n){return verify9(b,n);}
int db_preview23(const unsigned char *b,unsigned n){
 if(!verify9(b,n)||get9(b+4)<=revision9())return 0;
 memcpy(active9,b,n);preview23=1;
 return source9==1?2:1;
}
void db_end23(void){if(preview23){preview23=0;db_load9();}}
const char*db_install9(const unsigned char*b,unsigned n){
 if(!verify9(b,n))return "验证失败，保留之前的规则。";
 db_load9();
 if(get9(b+4)<=revision9())return "检查完成，兼容性数据已是最新。返回查看软件版本。";
 int i=source9==1?2:1;
 FIL f;UINT put=0;
 if(f_open(&f,paths9[i],FA_WRITE|FA_CREATE_ALWAYS)!=FR_OK)return "Database write unavailable";
 int ok=f_write(&f,b,n,&put)==FR_OK&&put==n;
 if(f_close(&f)!=FR_OK||!ok||disk9(paths9[i])!=n||memcmp(b,candidate9,n))return "Database readback error";
 db_load9();return "已更新兼容性数据。返回查看软件版本。";
}
unsigned range9(const unsigned char*date,unsigned *hi){
 for(unsigned i=0;i<get9(active9+8);i++){
  const unsigned char*p=active9+16+i*16;
  if(!memcmp(p,date,8)){*hi=get9(p+12);return get9(p+8);}
 }
 *hi=0;return 0;
}
unsigned ceiling9(unsigned lo){
 for(unsigned i=0;i<get9(active9+8);i++){
  const unsigned char*p=active9+16+i*16;
  if(get9(p+8)==lo)return get9(p+12);
 }
 return 0;
}
// Use both endpoints from this target. Adjacent builds can share a minimum.
// 1 fully covered, 0 unknown or partial, -1 disjoint.
int support15(unsigned kind,unsigned v,unsigned lo,unsigned hi,unsigned cap){
 if(!lo||hi<lo||!v||kind>1)return 0;
 for(unsigned i=0;i<get9(active9+12);i++){
  const unsigned char*p=active9+16+16*(get9(active9+8)+i);
  if(get9(p)!=kind||get9(p+4)!=v)continue;
  unsigned low=get9(p+8),high=get9(p+12);
  if(cap&&cap<high)high=cap;
  if(high<low||hi<low||lo>high)return -1;
  return lo>=low&&hi<=high;
 }
 return 0;
}
/* Legacy offline DB diagnostics. Launcher operations always use support15. */
int support9(unsigned kind,unsigned v,unsigned lo,unsigned cap){
 return support15(kind,v,lo,ceiling9(lo),cap);
}
static const char *cats10[]={"nxboot/indexA.bin","nxboot/indexB.bin","nxwifi/indexA.bin","nxwifi/indexB.bin"};
static unsigned char buf10[5120];
static unsigned last10,vers10[4],use10;
static unsigned catread(unsigned i){
 FIL f;UINT got=0;if(f_open(&f,cats10[i],FA_READ)!=FR_OK)return 0;
 unsigned n=f_size(&f);
 int ok=n<=sizeof buf10&&f_read(&f,buf10,n,&got)==FR_OK&&got==n;
 return f_close(&f)==FR_OK&&ok?valid10(buf10,n):0;
}
unsigned latest10(unsigned c){return c<4?vers10[c]:last10;}
void load10(void){
 last10=0;use10=1;memset(vers10,0,sizeof vers10);
 for(unsigned i=0;i<sizeof cats10/sizeof cats10[0];i++){
  unsigned v=catread(i);if(v<=last10)continue;
  use10=i&1;last10=v;
  vers10[0]=cat32(buf10+16);vers10[1]=cat32(buf10+312);
  vers10[2]=cat32(buf10+908);vers10[3]=cat32(buf10+608);
 }
}
int cache10(const unsigned char*b,unsigned n){
 unsigned serial=valid10(b,n);if(!serial||serial<last10)return 0;
 if(serial==last10)return 1;
 unsigned i=1-use10;FIL f;UINT wrote=0;
 if(f_open(&f,cats10[i],FA_CREATE_ALWAYS|FA_WRITE)!=FR_OK)return 0;
 int ok=f_write(&f,b,n,&wrote)==FR_OK&&wrote==n;
 if(f_close(&f)!=FR_OK||!ok||catread(i)!=serial||memcmp(b,buf10,n))return 0;
 load10();return last10==serial;
}
