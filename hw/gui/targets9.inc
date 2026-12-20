#define MAXEMU 24
typedef struct {char path[56],range[44],label[48],id[8];unsigned base,lo,index,exact;} Target;
static Target targets[MAXEMU];
static unsigned nt,choice,real9,hkver;
static char realtext[64],dbpath9[192];
static unsigned hk_header(const u8*p){
 if(memcmp(p,"ICTC",4))return 0;
 unsigned v=0;for(int i=4;i<7;i++){if(p[i]<'0'||p[i]>'9')return 0;v=(v<<8)|(p[i]-'0');}
 return v<<8;
}
static unsigned hk_scan(void){
 u8 h[8];FILINFO fi;
 for(unsigned i=0;i<ARRAY_SIZE(hk);i++)
  if(f_stat(hk[i],&fi)==FR_OK&&fi.fsize>=0x120&&fi.fsize<=0x2ff00)
   return read_at(hk[i],0x118,h,8)?hk_header(h):0;
 return 0;
}
static int target_read(Target*t){
 char p[100];FILINFO fi;u8 raw[4];
 t->lo=t->base=0;strcpy(t->range,"Unknown");
 s_printf(p,"%s/raw_based",t->path);
 FRESULT r=f_stat(p,&fi);
 if(r==FR_OK){
  if(fi.fsize!=4||!read_at(p,0,raw,4))return 0;
  unsigned base=get32le(raw);
  if(!base||sd_storage.sec_cnt<=0x800||base>=sd_storage.sec_cnt-0x800)return 0;
  s_printf(p,"%s/file_based",t->path);if(f_stat(p,&fi)!=FR_NO_FILE)return 0;
  t->base=base;
  if(sdmmc_storage_read(&sd_storage,base+0x800,1,sector))return 0;
 }else if(r==FR_NO_FILE){
  s_printf(p,"%s/file_based",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR))return 0;
  s_printf(p,"%s/eMMC/00",t->path);
  if(f_stat(p,&fi)!=FR_OK||(fi.fattrib&AM_DIR)||fi.fsize<512)return 0;
  s_printf(p,"%s/eMMC/BOOT0",t->path);
  if(!read_at(p,0x100000,sector,512))return 0;
 }else return 0;
 t->lo=identify(t->range);return t->lo!=0;
}
static int safe9(const char*s){
 if(!*s)return 0;
 for(;*s;s++)if(!((*s>='0'&&*s<='9')||(*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||*s=='_'||*s=='-'))return 0;
 return 1;
}
static void enumerate9(void){
 nt=choice=0;memset(targets,0,sizeof targets);DIR d;FILINFO fi;
 if(f_opendir(&d,"emuMMC")!=FR_OK)return;
 while(nt<MAXEMU&&f_readdir(&d,&fi)==FR_OK&&fi.fname[0]){
  if(!(fi.fattrib&AM_DIR)||strlen(fi.fname)>40||!safe9(fi.fname))continue;
  Target*t=&targets[nt];s_printf(t->path,"emuMMC/%s",fi.fname);
  char p[100];FILINFO marker;s_printf(p,"%s/raw_based",t->path);
  if(f_stat(p,&marker)!=FR_OK){
   s_printf(p,"%s/file_based",t->path);
   if(f_stat(p,&marker)!=FR_OK)continue;
  }
  target_read(t);nt++;
 }
 f_closedir(&d);
 for(unsigned i=0;i<nt;i++)for(unsigned k=i+1;k<nt;k++){
  if(targets[i].base&&targets[i].base==targets[k].base)targets[i].lo=targets[k].lo=0;
  if(strcmp(targets[i].path,targets[k].path)>0){Target tmp=targets[k];targets[k]=targets[i];targets[i]=tmp;}
 }
}
static int unique9(link_t*list,const char*id){
 unsigned count=0;
 LIST_FOREACH_ENTRY(ini_sec_t,s,list,link){
  if(s->type!=INI_CHOICE)continue;
  LIST_FOREACH_ENTRY(ini_kv_t,k,&s->kvs,link)if(!strcmp(k->key,"id")&&!strcmp(k->val,id))count++;
 }
 return count==1;
}
static void entries(void){
 LIST_INIT(list);
 if(ini_parse(&list,"bootloader/hekate_ipl.ini",false))return;
 unsigned i=0;
 LIST_FOREACH_ENTRY(ini_sec_t,sec,&list,link){
  if(sec->type!=INI_CHOICE)continue;
  if(!i){if(strcmp(sec->name,"config"))break;i++;continue;}
  if(i>255||!strcmp(sec->name,"config"))break;
  int stock=0,sys=0,emu=0,pkg=0,bad=0;unsigned flags=0;
  const char*path=NULL,*id=NULL;
  LIST_FOREACH_ENTRY(ini_kv_t,kv,&sec->kvs,link){
   const char*k=kv->key,*v=kv->val;
   unsigned bit=!strcmp(k,"stock")?1:!strcmp(k,"emummc_force_disable")?2:!strcmp(k,"emummcforce")?4:0;
   if(bit){
    if((flags&bit)||(strcmp(v,"0")&&strcmp(v,"1")))bad=1;
    flags|=bit;if(bit==1)stock=*v=='1';if(bit==2)sys=*v=='1';if(bit==4)emu=*v=='1';
   }
   if(!strcmp(k,"id")){if(id)bad=1;id=v;}
   if(!strcmp(k,"emupath")){if(path)bad=1;path=v;}
   if(!strcmp(k,"pkg3")||!strcmp(k,"fss0")){
    if(strcmp(v,"atmosphere/package3")&&strcmp(v,"/atmosphere/package3"))bad=1;
    pkg++;
   }
   if(!strcmp(k,"payload")||!strcmp(k,"l4t")||!strcmp(k,"boot_prefixes"))bad=1;
  }
  unsigned type=stock?3:emu?2:1;
  if(!bad&&sys!=emu&&!(stock&&emu)&&pkg==1&&strlen(sec->name)<48){
   if(!emu&&!path&&!slot[type]){slot[type]=i;strcpy(picked[type],sec->name);}
   if(emu&&(!id||(safe9(id)&&strlen(id)<8&&unique9(&list,id)))){
    for(unsigned j=0;j<nt;j++){
     Target*t=&targets[j];
     if(path&&strcmp(path,t->path))continue;
     if(t->index&&(!path||t->exact))continue;
     t->index=i;t->exact=path!=NULL;strcpy(t->label,sec->name);strcpy(t->id,id?id:"");
    }
   }
  }
  i++;
 }
 ini_free(&list);
}
static int encode9(u8*cfg,Target*t){
 if(!t->lo||!t->index||t->index>255)return 0;
 memset(cfg,0,0x84);
 cfg[0]=BOOT_CFG_AUTOBOOT_EN;
 if(t->id[0]){cfg[0]|=BOOT_CFG_FROM_ID;strcpy((char*)cfg+4,t->id);}
 else cfg[1]=t->index;
 if(!t->exact){cfg[0]|=BOOT_CFG_TO_EMUMMC;strcpy((char*)cfg+12,t->path);}
 return 1;
}
static int recheck9(u8*cfg){
 Target before=targets[choice],now=before;
 if(!target_read(&now)||now.base!=before.base||now.lo!=before.lo)return 0;
 for(unsigned i=0;i<nt;i++){targets[i].index=targets[i].exact=0;targets[i].id[0]=0;}
 entries();
 Target*t=&targets[choice];
 return t->index==before.index&&t->exact==before.exact&&!strcmp(t->id,before.id)&&
  !strcmp(t->label,before.label)&&encode9(cfg,t);
}
static const char*stat9(int s){return s>0?"OK":s<0?"No":"?";}
static int am9(unsigned v){return limit?support9(0,ams&0xffffff00,v,limit):0;}
static int he9(unsigned v){return support9(1,hkver,v,0);}
static void both9(char*s,unsigned v){s_printf(s,"AMS %s    Hekate %s",stat9(am9(v)),stat9(he9(v)));}
static int any9(unsigned c,unsigned v,unsigned cap){
 if(support9(c,v,real9,cap)==1)return 1;
 for(unsigned j=0;j<nt;j++)if(support9(c,v,targets[j].lo,cap)==1)return 1;
 return 0;
}
int install_ok9(unsigned c,unsigned v,unsigned cap){return any9(c,v,cap);}
