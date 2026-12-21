#ifndef WIFI_TIMING16_H
#define WIFI_TIMING16_H

#include "../wifi_mbox.h"

/* Only counters survive a connection. Do not retain the mailbox, SSID,
 * BSSID, addresses, credentials, URL or token on the diagnostics screen. */
typedef struct {
    unsigned available, automatic, directed, fallback, retried, catalog_retries;
    unsigned has_ip, verified, ip_ms, ready_ms;
    unsigned radio, join, auth, dhcp, gateway, ntp, dns, tcp, tls, catalog;
    unsigned linked, keyed, synced, ntp_disabled, steps;
} wifi_timing16_t;
extern wifi_timing16_t last_wifi16;

/* Snapshot after stopping CPU0, before another scan reuses the mailbox.
 * TIMERUS wraps in ~71 min. A connection is bounded well below that.
 * start_us includes SD preparation and, when applicable, the first attempt.
 * Per-stage values describe the final attempt, independent of GUI polling. */
static inline void snapshot16(wifi_timing16_t *d, const volatile wifi_mbox_t *w,
                              unsigned start_us, int retry){
    if(!w->join_req||w->magic!=WIFI_MBOX_MAGIC)return;
    unsigned fallback=retry?(d->directed||d->fallback):
                       (w->hint_chanspec16&&!w->hint_used16);
    *d=(wifi_timing16_t){
        .available=1,.automatic=w->use_saved13,.directed=w->hint_used16,
        .fallback=fallback,.retried=retry,.catalog_retries=w->catalog_retries16,
        .has_ip=!!w->ip_addr,.verified=!!w->catlen,
        .ip_ms=w->ip_addr?(w->lease_us16-start_us)/1000u:0,
        .ready_ms=w->catlen?(w->verified_us16-start_us)/1000u:0,
        .radio=w->radio_ms16,.join=w->join_ms,.auth=w->auth_ms16,
        .dhcp=w->dhcp_ms,.gateway=w->gateway_ms16,.ntp=w->ntp_ms16,
        .dns=w->dns_ms16,.tcp=w->tcp_ms16,.tls=w->tls_ms16,.catalog=w->catalog_ms16,
        .linked=w->link_up,.keyed=w->keyed,.synced=w->ntp_status,
        .ntp_disabled=w->ntp_disabled,.steps=w->catalog_steps16
    };
}
#endif
