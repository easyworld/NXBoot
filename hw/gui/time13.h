/* Include once in gui_wifi.c. RTC remains read-only. */
extern unsigned board13(void);
static const char *clock_source;
#define NYX13 "bootloader/nyx.ini"
#define OLD13 "bootloader/nxbtime.old"
#define NEW13 "bootloader/nxbtime.new"
#define TX13 "nxboot/nyxclock.txn"
#define MAX_INI13 8192u
static u8 original13[MAX_INI13],edited13[MAX_INI13],check13[MAX_INI13];
static int read_time13(const char *path,void*dst,unsigned max){
    FIL f; UINT n=0;
    FRESULT r=f_open(&f,path,FA_READ);
    if(r==FR_NO_FILE||r==FR_NO_PATH)return 0;
    if(r!=FR_OK)return -1;
    int ok=f_size(&f)>0&&f_size(&f)<=max&&f_read(&f,dst,f_size(&f),&n)==FR_OK&&n==f_size(&f);
    return f_close(&f)==FR_OK&&ok?(int)n:-1;
}
static int write_time13(const char*path,const void*src,u32 len,int replace){
    FIL f;UINT n=0;
    if(len>MAX_INI13||f_open(&f,path,FA_WRITE|(replace?FA_CREATE_ALWAYS:FA_CREATE_NEW))!=FR_OK)return 0;
    int ok=f_write(&f,src,len,&n)==FR_OK&&n==len;
    if(f_close(&f)==FR_OK&&ok&&read_time13(path,check13,len)==(int)len&&!memcmp(src,check13,len))return 1;
    f_unlink(path); /* only a file just created by this operation */
    return 0;
}
static int valid_utc13(u32 t){return t>=1735689600u&&t<4102444800u;}
static u32 rtc13(rtc_time_t *t){
    max77620_rtc_get_time(t);
    if(t->year<2000||t->year>=2100||!t->month||t->month>12||!t->day||t->day>31||
       t->hour>23||t->min>59||t->sec>59)return 0;
    u32 raw=max77620_rtc_date_to_epoch(t);
    rtc_time_t check;
    max77620_rtc_epoch_to_date(raw,&check);
    return check.year==t->year&&check.month==t->month&&check.day==t->day?raw:0;
}
typedef struct {u32 magic,id,seq,rtc,utc,crc;} stamp13;
static const char *const slots13[]={"nxboot/clockA.dat","nxboot/clockB.dat"};
static u32 checksum13(const void *p,u32 len){return crc32_calc(0,(const u8*)p,len);}
static int load_stamp13(stamp13 *best){
    int slot=-1;
    memset(best,0,sizeof *best);
    u32 id=board13();
    for(int i=0;i<2;i++){
        stamp13 s;
        if(read_time13(slots13[i],&s,sizeof s)==(int)sizeof s&&s.magic==0x3143544eu&&s.id==id&&
           s.seq>best->seq&&valid_utc13(s.utc)&&s.rtc>=946684800u&&s.rtc<4102444800u&&
           s.crc==checksum13(&s,sizeof s-4)){*best=s;slot=i;}
    }
    return slot;
}
unsigned last_sync13(void){
    stamp13 s;
    if(!g_sd_ok||sd_mount()||load_stamp13(&s)<0)return 0;
    return s.utc;
}
static void get_tls_time(rtc_time_t *rtc){
    stamp13 s;
    int have=g_sd_ok&&!sd_mount()&&load_stamp13(&s)>=0;
    u32 raw=rtc13(rtc),utc=raw;
    W->recent_time16=0;
    clock_source="RTC";
    /* Reconstruct UTC using elapsed RTC seconds, never the Nyx wall clock. */
    if(have&&raw>=s.rtc&&raw-s.rtc<=180u*86400u&&valid_utc13(s.utc+(raw-s.rtc))){
        utc=s.utc+(raw-s.rtc);
        clock_source="SD UTC";
        /* A raw calendar or an old saved offset never gets the short round. */
        W->recent_time16=(raw-s.rtc<=86400u);
    }
    W->epoch=utc;
    max77620_rtc_epoch_to_date(utc,rtc);
}

typedef struct {u32 magic,oldlen,oldcrc,newlen,newcrc,crc;} txn13;
static int matches_time13(const char*path,u32 len,u32 crc){
    return read_time13(path,check13,len)==(int)len&&checksum13(check13,len)==crc;
}
static int absent13(const char *path){FILINFO fi;return f_stat(path,&fi)==FR_NO_FILE;}
/* Only recover files matching the checksummed intent. Leave conflicts alone. */
void recover_time13(void){
    txn13 tx;
    if(read_time13(TX13,&tx,sizeof tx)!=(int)sizeof tx||tx.magic!=0x3158544eu||
       tx.crc!=checksum13(&tx,sizeof tx-4)||!tx.oldlen||tx.oldlen>MAX_INI13||
       !tx.newlen||tx.newlen>MAX_INI13)return;
    if(absent13(NYX13)){
        if(!matches_time13(OLD13,tx.oldlen,tx.oldcrc)||f_rename(OLD13,NYX13)!=FR_OK)return;
    }
    if(!matches_time13(NYX13,tx.oldlen,tx.oldcrc)&&!matches_time13(NYX13,tx.newlen,tx.newcrc))return;
    if(!absent13(OLD13)&&(!matches_time13(OLD13,tx.oldlen,tx.oldcrc)||f_unlink(OLD13)!=FR_OK))return;
    if(!absent13(NEW13)&&(!matches_time13(NEW13,tx.newlen,tx.newcrc)||f_unlink(NEW13)!=FR_OK))return;
    f_unlink(TX13);
}
static int commit_nyx13(u32 before,u32 after){
    txn13 tx={0x3158544eu,before,checksum13(original13,before),after,checksum13(edited13,after),0};
    tx.crc=checksum13(&tx,sizeof tx-4);
    if(!absent13(OLD13)||!absent13(NEW13)||!write_time13(TX13,&tx,sizeof tx,0))return 0;
    int ok=write_time13(NEW13,edited13,after,0)&&matches_time13(NYX13,before,tx.oldcrc)&&
        f_rename(NYX13,OLD13)==FR_OK&&f_rename(NEW13,NYX13)==FR_OK&&matches_time13(NYX13,after,tx.newcrc);
    recover_time13();
    return ok;
}
static int parse_hex13(const u8*s,unsigned n,u32*out){
    int neg=n&&s[0]=='-';
    if(neg){s++;n--;}
    if(n>=2&&s[0]=='0'&&(s[1]=='x'||s[1]=='X')){s+=2;n-=2;}
    if(!n||n>8)return 0;
    u32 v=0;
    for(unsigned i=0;i<n;i++){
        int c=s[i];
        if(c>='0'&&c<='9')v=v*16+c-'0';
        else if((c|32)>='a'&&(c|32)<='f')v=v*16+(c|32)-'a'+10;
        else return 0;
    }
    if(neg&&v>0x80000000u)return 0;
    *out=neg?0u-v:v;return 1;
}
/* Hekate v6.5.6 nyx_gui/{nyx.c,frontend/gui_options.c}: timeoffset is
 * standard local time minus raw RTC, in hexadecimal seconds. 1 means no
 * correction. Nyx applies its own timedst adjustment after the offset. */
static int sync_nyx13(u32 raw,u32 utc,int zone){
    if(zone==2001)return 0;
    if(zone!=2000&&(zone< -720||zone>840||zone%15))return 4;
    recover_time13();
    int n=read_time13(NYX13,original13,MAX_INI13);
    if(!n)return 0;
    if(n<0)return 8;
    int active=0,seen=0,from=0,to=0,insert=0,known=0,crlf=0;
    u32 prior=0;
    for(int start=0;start<n;){
        int end=start;
        while(end<n&&original13[end]!='\n'){
            if(!original13[end]||end-start>500)return 4;
            end++;
        }
        int next=end+(end<n),cr=end>start&&original13[end-1]=='\r';
        end-=cr;
        const u8 *s=original13+start;
        int l=end-start;
        for(int i=0;i<l;i++)if(s[i]=='\r')return 4;
        if(l&&s[0]=='['){
            active=l==8&&!memcmp(s,"[config]",8);
            if(active){if(seen++)return 4;insert=next;crlf=cr;}
        }else if(!l||s[0]=='#'||s[0]=='{')active=0;
        else if(active){
            if(l>=11&&!memcmp(s,"timeoffset=",11)){
                if(from)return 4;
                from=start+11;to=end;
                while(to>from&&(original13[to-1]==' '||original13[to-1]=='\t'))to--;
                if(!parse_hex13(original13+from,to-from,&prior))return 4;
            }else if((l>8&&!memcmp(s,"timedst=",8))||(l>8&&!memcmp(s,"themebg=",8))||
                     (l>11&&!memcmp(s,"themecolor=",11)))known=1;
            else if(l>=10&&!memcmp(s,"timeoffset",10))return 4;
        }
        start=next;
    }
    if(!seen||(!from&&!known))return 4;
    if(zone==2000){
        if(prior<=1)return 4;
        /* Infer only a standard time zone already within three minutes
         * of a quarter-hour. Ambiguous or unconfigured clocks need user input. */
        long long wall=(long long)raw+(int)prior-utc;
        if(wall< -43380||wall>50580)return 4;
        int delta=(int)wall,nearest=(delta+(delta<0?-450:450))/900*900;
        if(delta-nearest>180||nearest-delta>180)return 4;
        zone=nearest/60;
    }
    long long adjustment=(long long)utc+zone*60-raw;
    if(adjustment< -2147483647LL||adjustment>2147483647LL)return 4;
    u32 offset=adjustment?(u32)adjustment:1;
    if(from&&prior&&((u32)(offset-prior+2u)<=4u))return 2;
    if(!from)from=to=insert;
    char digits[32];
    s_printf(digits,from==insert?(crlf?"timeoffset=%08X\r\n":"timeoffset=%08X\n"):"%08X",offset);
    unsigned len=strlen(digits),size=from+len+n-to;
    if(size>MAX_INI13)return 8;
    memcpy(edited13,original13,from);
    memcpy(edited13+from,digits,len);
    memcpy(edited13+from+len,original13+to,n-to);
    return commit_nyx13(n,size)?2:8;
}
/* Flags: 1 UTC saved, 2 Nyx current, 4 no safe local time zone/config,
 * 8 storage error. Only persist multi-source NTP after verified metadata. */
static int save_time13(int accepted,int zone){
    if(!accepted||!W->join_req||W->ntp_status!=2||W->ntp_votes<2||
       !W->ntp_peer||!W->ntp_index||W->ntp_peer==W->ntp_index||
       !valid_utc13(W->epoch)||W->elapsed>2460000u)return 0;
    u32 utc=W->epoch+W->elapsed/1000;
    rtc_time_t t;u32 raw=rtc13(&t);
    if(!valid_utc13(utc)||!raw)return 0;
    if(!g_sd_ok||sd_mount())return 8;
    stamp13 prior,s;
    int slot=load_stamp13(&prior);
    if(slot>=0&&utc+300u<prior.utc)return 0;
    s=(stamp13){0x3143544eu,board13(),prior.seq+1,raw,utc,0};
    s.crc=checksum13(&s,sizeof s-4);
    if(!s.seq||!write_time13(slots13[slot==0?1:0],&s,sizeof s,1))return 8;
    return 1|sync_nyx13(raw,utc,zone);
}
