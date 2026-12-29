/* One opt-in catalog check per session, independent of the foreground UI
 * and transfer state. Only the foreground path can install components. */
extern int cache_only23(wlanfw_t*);
static int idle_running23;
static u32 idle_begin23,idle_tick23;
unsigned notice_now23(void){
    rtc_time_t t;
    return rtc13(&t);
}
void notice_stop23(void){
    if(!idle_running23)return;
    wifi_chip_stop();
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    gui_clock_fast(true);
    crypto_wipe((void*)W,sizeof *W);
    idle_running23=0;
}
static int begin_notice23(void){
#ifdef HAVE_CPU_WIFI
    if(s_running||s_chip_up||!g_sd_ok||sd_mount())return -1;
    read_prefs14();
    if(disabled13)return -1;
    network13_t n;
    int ok=profile13(&n)==1;
    if(ok&&!s_fw_ok)s_fw_ok=cache_only23(&s_fw);
    if(!ok||!s_fw_ok){crypto_wipe(&n,sizeof n);return -1;}
    memset((void*)W,0,sizeof *W);
    /* Component 2 exits immediately after verified catalog download. */
    const char *stage_failure=NULL;
    if(!stage_radio23(2,&stage_failure)||!transfer14(0)||!seed_radio23()){
        crypto_wipe(&n,sizeof n);crypto_wipe((void*)W,sizeof *W);return -1;
    }
    W->retry_count=0;W->connect_timeout=4;
    rtc_time_t t;get_tls_time(&t);
    W->join_req=W->use_saved13=1;
    memcpy((void*)W->join_ssid,n.ssid,sizeof n.ssid);
    memcpy((void*)W->saved_psk13,n.psk,32);
    load_hint16(&n);crypto_wipe(&n,sizeof n);
    W->in_magic=WIFI_MBOX_MAGIC;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    gui_clock_fast(false);log_silence(true);
    idle_running23=1;idle_begin23=idle_tick23=get_tmr_ms();
    const char *err=wifi_cpu0_launch(cpu_wifi_bin,cpu_wifi_bin_size,WIFI_IMG_ADDR);
    log_silence(false);
    if(err){notice_stop23();return -1;}
    return 0;
#else
    return -1;
#endif
}
int notice_poll23(void){
    if(!idle_running23)return begin_notice23();
    u32 now=get_tmr_ms();
    if(now-idle_tick23<100)return 0;
    idle_tick23=now;
    bpmp_mmu_maintenance(BPMP_MMU_MAINT_CLN_INV_WAY,false);
    volatile cpu_mbox_t*mb=(volatile cpu_mbox_t*)CPU_MBOX_ADDR;
    if(now-idle_begin23>=18000||mb->exc_taken==CPU_MBOX_EXC)return -1;
    if(W->done!=WIFI_MBOX_DONE)return 0;
    if(W->magic!=WIFI_MBOX_MAGIC||W->component!=2||W->result!=WIFI_OK||
       W->net_step!=WIFI_NET_REACHED||!W->catlen||W->catlen>sizeof W->catalog)return -1;
    static u8 copy[sizeof W->catalog];
    unsigned size=W->catlen;
    if(size>sizeof copy)return -1;
    memcpy(copy,(const void*)W->catalog,size);
    notice_stop23();
    return g_sd_ok&&!sd_mount()&&cache10(copy,size)?1:-1;
}
