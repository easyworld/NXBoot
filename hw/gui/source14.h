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
/* NX Boot configuration. Include once after profile13.h. */
#define CFG14 "nxboot/config.ini"
#define OLD_CFG14 "nxboot/nxbconf.old"
#define NEW_CFG14 "nxboot/nxbconf.new"
typedef struct {
 char url[192],token[97];
 int use,fallback,timeout,retry,ntp,auto_connect,sync,tz;
} settings14;
static void defaults14(settings14*c){
 memset(c,0,sizeof *c);
 c->fallback=c->ntp=1;c->timeout=10;c->retry=4;
 c->auto_connect=c->sync=-1;c->tz=2002;
}
static int number14(const char*s,int max){
 int n=0;
 if(!*s)return -1;
 while(*s){
  if(*s<'0'||*s>'9')return -1;
  n=n*10+*s++-'0';
  if(n>max)return -1;
 }
 return n;
}
static int zone14(const char*s){
 if(!strcmp(s,"auto"))return 2000;
 if(!strncmp(s,"UTC",3))s+=3;
 if((*s!='+'&&*s!='-')||strlen(s)!=6||s[3]!=':')return 2002;
 char h[]={s[1],s[2],0};
 int hours=number14(h,14),minutes=number14(s+4,59);
 if(hours<0||minutes<0)return 2002;
 int z=(hours*60+minutes)*(s[0]=='-'?-1:1);
 return zone_ok13(z)?z:2002;
}
static int url14(settings14*c,const char*v){
 unsigned n=strlen(v);
 if(n>=sizeof c->url)return 0;
 strcpy(c->url,v);
 if(!n)return 1;
 if(v[n-1]!='/'){
  if(n>=sizeof c->url-1)return 0;
  strcat(c->url,"/");
 }
 return safe_prefix14(c->url);
}
static int opt14(settings14*c,int sec,char*k,char*v){
 if(sec==1){
  if(!strcmp(k,"source")){
   if(!strcmp(v,"github"))c->use=0;
   else if(!strcmp(v,"custom")||!strcmp(v,"cloudflare"))c->use=1;
   else return -1;
   return 1;
  }
  if(!strcmp(k,"custom_url"))return url14(c,v)?2:-1;
  if(!strcmp(k,"token")){
   if(!safe_token14(v))return -1;
   strcpy(c->token,v);return 4;
  }
  if(!strcmp(k,"fallback_github"))return (c->fallback=number14(v,1))>=0?8:-1;
  if(!strcmp(k,"connect_timeout"))return (c->timeout=number14(v,30))>=3?16:-1;
  if(!strcmp(k,"retry_count"))return (c->retry=number14(v,4))>=0?32:-1;
 }
 if(sec==2&&!strcmp(k,"auto_connect"))return (c->auto_connect=number14(v,1))>=0?64:-1;
 if(sec==3){
  if(!strcmp(k,"ntp_enabled"))return (c->ntp=number14(v,1))>=0?128:-1;
  if(!strcmp(k,"sync_hekate"))return (c->sync=number14(v,1))>=0?256:-1;
  if(!strcmp(k,"timezone"))return (c->tz=zone14(v))!=2002?512:-1;
 }
 return 0;
}
static char*trim14(char*s){
 while(*s==' '||*s=='\t')s++;
 char*e=s+strlen(s);
 while(e>s&&(e[-1]==' '||e[-1]=='\t'||e[-1]=='\r'))*--e=0;
 return s;
}
static int append14(unsigned*used,const char*data,unsigned len){
 if(len>MAX_INI13-*used)return 0;
 memcpy(edited13+*used,data,len);*used+=len;return 1;
}
/* Preserve comments and extension fields, refusing ambiguous duplicate keys. */
static int parse14(settings14*c,unsigned n,unsigned*keep){
 int seen=0,sec=0;unsigned i=0,header=0,header_len=0;
 if(n>=3&&!memcmp(original13,"\xef\xbb\xbf",3))i=3;
 *keep=0;
 while(i<n){
  unsigned start=i;
  while(i<n&&original13[i]!='\n'){
   if(!original13[i]||i-start>=510)return 0;
   i++;
  }
  char*line=(char*)check13;
  memcpy(line,original13+start,i-start);line[i-start]=0;
  if(i<n)i++;
  char*k=trim14(line);int field=0;
  if(*k=='['){
   if(k[strlen(k)-1]!=']')return 0;
   sec=!strcmp(k,"[update]")?1:!strcmp(k,"[network]")?2:!strcmp(k,"[time]")?3:0;
  }else if(sec&&*k&&*k!='#'&&*k!=';'){
   char*v=k;while(*v&&*v!='=')v++;
   if(!*v)return 0;
   *v++=0;field=opt14(c,sec,trim14(k),trim14(v));
   if(field<0||(field&seen))return 0;
   seen|=field;
  }
  if(*k=='['){header=start;header_len=i-start;if(sec)continue;header_len=0;}
  if(!field&&*k){
   if(header_len&&!append14(keep,(char*)original13+header,header_len))return 0;
   header_len=0;
   if(!append14(keep,(char*)original13+start,i-start))return 0;
  }
 }
 if(!(seen&7)){c->use=1;strcpy(c->url,"https://1.15.230.234/nxboot/");}
 if(*c->token&&!strcmp(c->url,"https://1.15.230.234/nxboot/"))return 0;
 return (!c->use||*c->url)&&(!*c->token||*c->url);
}
static void wipe_conf14(void){
 crypto_wipe(original13,MAX_INI13);crypto_wipe(edited13,MAX_INI13);crypto_wipe(check13,MAX_INI13);
}
static int load_cfg14(settings14*c,unsigned*keep){
 defaults14(c);*keep=0;
 if(!g_sd_ok||sd_mount())return -1;
 int n=read_time13(CFG14,original13,MAX_INI13);
 if(!n){
  n=read_time13(OLD_CFG14,original13,MAX_INI13);
  if(n>0&&f_rename(OLD_CFG14,CFG14)!=FR_OK)return -1;
 }
 if(n<0||!parse14(c,n,keep))return -1;
 /* Clean up a completed transaction interrupted after the commit rename. */
 if(n>0)erase13(OLD_CFG14);
 return n;
}
static int config14(settings14*c){
 unsigned keep;int n=load_cfg14(c,&keep);
 wipe_conf14();
 if(n<0)defaults14(c);
 return n>=0;
}
static int merge14(unsigned*keep,const char*section,const char*values){
 /* Insert options after an existing section when it has extension keys. */
 unsigned len=strlen(values),key=strlen(section);
 for(unsigned i=0;i<*keep;){
  unsigned start=i;while(i<*keep&&edited13[i]!='\n')i++;
  unsigned n=i-start;if(i<*keep)i++;
  if(n>510)return 0;
  memcpy(check13,edited13+start,n);check13[n]=0;
  if(strcmp(trim14((char*)check13),section))continue;
  if(len>MAX_INI13-*keep)return 0;
  for(unsigned j=*keep;j>i;j--)edited13[j+len-1]=edited13[j-1];
  memcpy(edited13+i,values,len);*keep+=len;return 1;
 }
 return append14(keep,section,key)&&append14(keep,"\n",1)&&append14(keep,values,len);
}
static int replace14(settings14*c,int exists,unsigned keep){
 char s[550],tz[20];
 if(keep&&edited13[keep-1]!='\n'&&!append14(&keep,"\n",1))return 0;
 if(c->tz>=2000)strcpy(tz,"auto");
 else{
  int m=c->tz<0?-c->tz:c->tz;
  s_printf(tz,"%s%02d:%02d",c->tz<0?"-":"+",m/60,m%60);
 }
 s_printf(s,"auto_connect=%d\n",c->auto_connect);
 if(!merge14(&keep,"[network]",s))return 0;
 s_printf(s,"ntp_enabled=%d\nsync_hekate=%d\ntimezone=%s\n",c->ntp,c->sync,tz);
 if(!merge14(&keep,"[time]",s))return 0;
 s_printf(s,"source=%s\ncustom_url=%s\nfallback_github=%d\nconnect_timeout=%d\nretry_count=%d\ntoken=%s\n",
 c->use?"custom":"github",c->url,c->fallback,c->timeout,c->retry,c->token);
 int ok=merge14(&keep,"[update]",s);
 crypto_wipe(s,sizeof s);
 if(!ok||!erase13(NEW_CFG14)||!write_time13(NEW_CFG14,edited13,keep,0))return 0;
 if(exists&&(!erase13(OLD_CFG14)||f_rename(CFG14,OLD_CFG14)!=FR_OK))return 0;
 if(f_rename(NEW_CFG14,CFG14)!=FR_OK){
  if(exists)f_rename(OLD_CFG14,CFG14);
  return 0;
 }
 erase13(OLD_CFG14);
 return 1;
}
static void resolve14(settings14*c){
 if(c->auto_connect<0)c->auto_connect=!disabled13;
 if(c->sync<0)c->sync=c->tz==2002?zone13!=2001:1;
 if(c->tz==2002)c->tz=zone13==2001?2000:zone13;
}
static void read_prefs14(void){
 prefs_load13();settings14 c;
 if(config14(&c)){
  resolve14(&c);disabled13=!c.auto_connect;zone13=c.sync?c.tz:2001;
 }
 crypto_wipe(&c,sizeof c);
}
int source_info14(char*url,int*enabled,int*fallback){
 settings14 c;int valid=config14(&c);
 strcpy(url,c.url);*enabled=c.use;*fallback=c.fallback;
 crypto_wipe(&c,sizeof c);return valid;
}
int set_source14(int action,const char*value,int off,int zone){
 prefs_load13();
 settings14 c;unsigned keep;int n=load_cfg14(&c,&keep),ok=0;
 if(n<0)goto end;
 resolve14(&c);
 if(action==0)c.use=0;
 else if(action==1){if(!*c.url)goto end;c.use=1;}
 else if(action==2)c.fallback=!c.fallback;
 else if(action==3){
  char old[192];strcpy(old,c.url);
  if(!url14(&c,value)||!*c.url)goto end;
  if(strcmp(c.url,old))crypto_wipe(c.token,sizeof c.token);
  c.use=1;
 }else if(action==4){
  if(!zone_ok13(zone))goto end;
  c.auto_connect=!off;c.sync=zone!=2001;if(c.sync)c.tz=zone;
 }else goto end;
 f_mkdir("nxboot");
 ok=replace14(&c,n>0,keep);
end:
 wipe_conf14();crypto_wipe(&c,sizeof c);return ok;
}
static int transfer14(int test){
 crypto_wipe((void*)W->source_url,sizeof W->source_url);
 crypto_wipe((void*)W->source_token,sizeof W->source_token);
 W->fallback_github=0;
 settings14 c;int ok=config14(&c);
 if(ok&&(test||c.use)&&*c.url){
  strcpy((char*)W->source_url,c.url);
  strcpy((char*)W->source_token,c.token);
  W->fallback_github=!test&&c.fallback;
 }else if(test)ok=0;
 W->connect_timeout=c.timeout;W->retry_count=c.retry;W->ntp_disabled=!c.ntp;
 crypto_wipe(&c,sizeof c);return ok;
}

