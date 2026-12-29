/* Diagnostic text is independent of the optional localized error code.
 * Work in place on a bounded copy, never on the provider's buffer. */
#pragma once
static inline int diag_hex23(char c){
    return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');
}
static inline int diag_word23(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';
}
static inline int diag_equal23(const char *p,unsigned len,const char *name){
    for(unsigned i=0;i<len;i++){
        char c=p[i];
        if(c>='A'&&c<='Z')c+='a'-'A';
        if(!name[i]||c!=name[i])return 0;
    }
    return !name[len];
}
static inline int sensitive_field23(const char *p,unsigned len){
    static const char *const names[]={
        "key","keys","secret","token","password","passwd","pwd","passphrase",
        "psk","ssid","bssid","mac","serial","serialno","sn","cookie","authorization",
        "apikey","auth","signature","sig","credential","session","sessionid","pin",
        "serial_number","mac_address","private_key","access_token","wifi_password"
    };
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
        unsigned k=strlen(names[i]);
        if(len>=k && (len==k||p[len-k-1]=='_'||p[len-k-1]=='-') &&
           diag_equal23(p+len-k,k,names[i]))return 1;
    }
    for(unsigned i=0;i+4<len;i++)
        if((p[i]=='_'||p[i]=='-')&&diag_equal23(p+i+1,3,"key")&&p[i+4]=='_')return 1;
    return 0;
}
static inline void mask_loader23(char *s){
    for(char *p=s;*p;){
        if(p[0]==':'&&p[1]=='/'&&p[2]=='/'){
            char *a=p+3,*q=a;
            while(*q&&*q!='/'&&*q!=' '&&*q!='?'&&*q!='@')q++;
            if(*q=='@')memset(a,'*',q-a);
        }
        if(!diag_word23(*p)){p++;continue;}
        char *name=p;
        while(diag_word23(*p))p++;
        unsigned len=p-name;
        int bearer=diag_equal23(name,len,"bearer")||diag_equal23(name,len,"basic");
        if(!bearer&&!sensitive_field23(name,len))continue;
        char *q=p;
        if(*q=='"'||*q=='\'')q++;
        while(*q==' ')q++;
        if(*q=='='||*q==':')q++;
        else if(!bearer||q==p)continue;
        while(*q==' ')q++;
        if(diag_equal23(name,len,"authorization")){
            char *scheme=q;
            while(diag_word23(*q))q++;
            if(*q==' '&&(diag_equal23(scheme,q-scheme,"bearer")||diag_equal23(scheme,q-scheme,"basic"))){
                while(*q==' ')q++;
            }else q=scheme;
        }
        char quote=(*q=='"'||*q=='\'')?*q++:0;
        char *value=q;
        while(*q){
            if(quote){
                if(*q==quote)break;
                if(*q=='\\'&&q[1])q++;
            }else{
                if(*q==','||*q==';'||*q=='&'||*q=='\r'||*q=='\n'||*q=='}')break;
                if(*q==' '){
                    char *next=q+1;
                    while(*next==' ')next++;
                    while(diag_word23(*next))next++;
                    if(*next=='='||*next==':')break;
                }
            }
            q++;
        }
        memset(value,'*',q-value);
        p=q;
    }
    for(char *p=s;*p;){
        if((unsigned char)*p<32||*p==127){*p++=' ';continue;}
        if(!diag_hex23(*p)){p++;continue;}
        char *a=p;
        while(diag_hex23(*p))p++;
        if(p-a>=32){memset(a,'*',p-a);continue;}
        if(p-a==2&&(*p==':'||*p=='-')){
            char *q=p;
            for(unsigned j=1;j<6&&*q==*p&&diag_hex23(q[1])&&diag_hex23(q[2]);j++)q+=3;
            if(q-a==17){memset(a,'*',17);p=q;}
        }
    }
}
