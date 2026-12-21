"""Run CPU0 association/handshake scheduling on a simulated clock and radio."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess


ROOT = Path(__file__).resolve().parents[1] / 'hw'
CPU = (ROOT / 'cpu_wifi/wifi.c').read_text(encoding='utf-8')


def section(first, following):
    start = CPU.index(first)
    return CPU[start:CPU.index(following, start)]


PREAMBLE = r'''
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include "wifi_mbox.h"
#include "cpu_wifi/net.h"
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
static wifi_mbox_t box, *W = &box;
static jmp_buf stopped;
static u32 clock_us, detail, attempts, length[2], installs, frames, reads;
static u32 join_start, posted_us, tx_polls, rx_polls, ip_frames;
static u8 sent[2][52];
static bool s_scan_done, s_txring_up, s_net_up;
static u32 s_scan_status;
static net_t s_net;
static struct { u32 len, pktid; } s_ioctl;
enum scenario {
    SOFTWARE, FIRMWARE, OPEN, REFUSED, MISSING, LINK_TIMEOUT, REJECTED,
    LINK_LOST, KEY_LOST, FAILED_FRAME, NO_M3, NO_KEYED, CHECK_ERROR,
    READ_FAILED, READ_SHORT, READ_INVALID, BAD_DMA, JOIN_BUSY,
    LINK_ERROR, ROAM_READING, ROAM_AFTER, SAME_PEER,
    BUSY_M2, BUSY_M4, DELAY_M4, MISSING_M4, FAILED_M2, FAILED_M4,
    LOST_M4, INVALID_M4, RESTART_M4, NO_ACK, BUSY_DHCP, READ_SLOW, READ_LOST,
    COMPAT, COMPAT_LOST, COMPAT_FAILED
};
static enum scenario scenario;
#define TIMERUS_CNTR_1US 0
static u32 rd32(u32 addr) { return clock_us; }
static void udelay(u32 v) { clock_us += v; }
static void hb(void) { ++W->heartbeat; }
static void set_step(u32 v) { W->step = v; }
static void mbox_flush(void) {}
static void handshake_rx(const u8 *p, u32 n) { assert(0); }
static void bss_add(const u8 *p, u32 n) { assert(0); }
static void wpa_mic(const u8 *key, const u8 *p, u32 len, u8 *mic) {}
static int tx_frame(const u8 *dst, const u8 *frame, u32 len);
static void finish(u32 code, u32 reason, const char *msg) {
    detail = reason;
    longjmp(stopped, code);
}
'''

DRIVER = r'''
static const u8 peer[] = {2, 1, 2, 3, 4, 5};
static void event(u8 type, u8 flags, u8 status) {
    u8 p[72] = {[12]=0x88,[13]=0x6c,[20]=0x10,[21]=0x18,[23]=1,
                [27]=flags,[31]=type,[35]=status,[39]=9};
    memcpy(p+48,peer,6);
    if (s_net_up && (scenario == ROAM_READING || scenario == ROAM_AFTER)) p[53]++;
    handle_event(p,sizeof(p));
}

static int ioctl(u32 cmd, u8 *buf, u32 len) {
    if (cmd == C_SET_KEY) {
        assert(frames == 2 && W->tx_eapol == 2 && W->txdone == 2);
        assert(!in_flight[0] && !in_flight[1] && s_hs.done);
        assert(now_us16() - posted_us >= 1000 && !s_net_up);
        ++installs;
        udelay(3000);
        if (scenario == KEY_LOST) event(E_DEAUTH_IND,0,0);
        return scenario == CHECK_ERROR ? 7 : 0;
    }
    assert(cmd == C_SET_SSID && attempts < 2 && len <= sizeof(sent[0]));
    if (!attempts) join_start = now_us16();
    length[attempts] = len;
    memcpy(sent[attempts++],buf,len);
    memset(buf,0xaa,len);  /* ioctl may overwrite the input */
    udelay(2000);
    if (scenario == MISSING) return -1;
    if (scenario == JOIN_BUSY) {
        event(E_LINK,E_FLAG_LINK,0);
        return 5;
    }
    return scenario == REFUSED && attempts == 1 ? 23 : 0;
}
static int ioctl_wait16(u32 cmd, u8 *buf, u32 len, u32 timeout) {
    assert(cmd == C_GET_VAR && !strcmp((char *)buf,"chanspec") && len == 9);
    assert(timeout <= 100 && W->keyed && !W->compat_join17);
    assert(net_bound15(&s_net) && !W->ip_addr && ip_frames == 2);
    assert(W->lease_us16 == now_us16() && !reads);
    ++reads;
    s_ioctl.len = scenario == READ_SHORT ? 2 : 4;
    s_ioctl.pktid = scenario == BAD_DMA ? 0 : PKT_IOCTLRESP;
    if (scenario == ROAM_READING) event(E_LINK,E_FLAG_LINK,0);
    if (scenario == READ_LOST) event(E_DISASSOC_IND,0,0);
    if (scenario == READ_SLOW) { udelay(100000); return -1; }
    put32(buf,scenario == READ_INVALID ? 0xffff : 0xe12a);
    return scenario == READ_FAILED ? -1 : 0;
}
static void fetch_assoc_rsn(void) {
    if (scenario == COMPAT) {
        assert(elapsed_ms16(join_start) >= 15000 && elapsed_ms16(join_start) < 15004);
        assert(W->heartbeat && s_hs.m2_pending && !W->keyed && !frames);
    } else {
        assert(elapsed_ms16(join_start) < 100);
    }
    udelay(3000);
}
static int flowring_create(const u8 *peer) { s_txring_up = true; udelay(4000); return 0; }
static u8 s_rsn[1], kRsnIe[1];
static u32 s_rsn_len;
static int tx_frame(const u8 *dst, const u8 *frame, u32 len) {
    assert(s_txring_up && !s_join_failed && !s_hs.failed && !s_net_up);
    assert(len >= 99 && frames < 2);
    u16 flags = get16be(frame+5);
    assert((flags & KEY_INFO_MIC) && !!(flags & KEY_INFO_SECURE) == (frames == 1));
    if (scenario == (frames ? BUSY_M4 : BUSY_M2)) return -1;
    posted_us = now_us16();
    in_flight[frames++] = true;
    return 0;
}
static int net_tx(void *ctx, const u8 *mac, u16 type, const u8 *body, u32 len) {
    assert(s_net_up && rx_polls && (W->keyed || scenario == OPEN));
    if (type == NET_ETH_IP) {
        assert(!reads && !W->ip_addr);
        ++ip_frames;
        if (scenario == BUSY_DHCP) return -1;
    }
    return 0;
}
static u32 net_rnd(void *ctx) { return 42; }

static void poll_d2h(void) {
    udelay(2000); /* real processing cost besides the poll-loop udelay */
    if (s_net_up) {
        ++rx_polls;
        if (scenario == BUSY_DHCP) return;
        if (W->ip_addr && (scenario == ROAM_AFTER || scenario == SAME_PEER))
            event(E_LINK,E_FLAG_LINK,0);
        if (net_ms(0) >= 8 && !s_net.dhcp_phase) {
            assert(ip_frames == 1 && !reads);
            s_net.ip = 1;
            s_net.dhcp_phase = 1;
            s_net.t_next = s_net.tries = 0;
        }
        if (scenario == NO_ACK) return;
        if (net_ms(0) >= 20 && s_net.dhcp_phase == 1) {
            assert(ip_frames == 2 && !reads && !W->ip_addr);
            s_net.state = NET_BOUND;
            s_net.dhcp_phase = 2;
            s_net.dhcp_ms = net_ms(0) - s_net.dhcp_t0;
            s_net.gw = 2;
            s_net.t_next = s_net.tries = 0;
        }
        if (net_ms(0) >= 50) s_net.gw_known = true;
        return;
    }
    if (scenario == LINK_TIMEOUT) return;
    if (!s_link_up) {
        event(E_LINK,E_FLAG_LINK,0);
        if (scenario == REJECTED) event(E_SET_SSID,0,1);
        if (scenario == LINK_ERROR) event(E_LINK,E_FLAG_LINK,1);
        if (scenario == LINK_LOST) event(E_LINK,0,0);
        if (scenario != OPEN && scenario != FIRMWARE && scenario != NO_KEYED)
            s_hs.have_m1 = s_hs.m2_pending = true;
    } else if (scenario == FIRMWARE) {
        event(E_PSK_SUP,0,WLC_SUP_KEYED);
    } else if (scenario == COMPAT_LOST && elapsed_ms16(join_start) >= 1000) {
        event(E_LINK,0,0);
    } else if (scenario == COMPAT_FAILED && elapsed_ms16(join_start) >= 1000) {
        s_hs.failed = true;
    } else if (scenario == FAILED_FRAME) {
        s_hs.failed = true;
    } else if (frames == 1 && scenario == FAILED_M2) {
        complete_tx17(PKT_TX,1);
    } else if (frames == 1 && scenario != NO_M3) {
        s_hs.m4_pending = true;
    } else if (frames == 2 && !s_hs.done) {
        ++tx_polls;
        /* M2 can finish after M4 has already been queued. A duplicate
         * completion and a packet from another slot are not M4 either. */
        complete_tx17(PKT_TX,0);
        complete_tx17(PKT_TX,1);
        complete_tx17(PKT_TX+FLOWRING_DEPTH,0);
        if (scenario == MISSING_M4 || (scenario == DELAY_M4 && tx_polls < 4))
            return;
        complete_tx17(PKT_TX+1,scenario == FAILED_M4);
        if (scenario == LOST_M4) event(E_LINK,0,0);
        if (scenario == INVALID_M4) s_hs.failed = true;
        if (scenario == RESTART_M4) s_hs.m2_pending = true;
    }
}
'''

CASES = r'''
static int run(enum scenario mode, u32 cs, u8 b0, bool saved) {
    memset(W,0,sizeof(*W));
    memset(&s_hs,0,sizeof(s_hs));
    memset(in_flight,0,sizeof(in_flight));
    s_link_up = s_keyed = s_join_failed = s_txring_up = s_net_up = s_peer_changed16 = false;
    detail = attempts = frames = installs = reads = 0;
    posted_us = tx_polls = rx_polls = ip_frames = 0;
    s_radio_start16 = UINT32_MAX - 34000;
    clock_us = s_radio_start16 + 29000;
    scenario = mode;
    W->use_saved13 = saved;
    W->compat_join17 = mode == COMPAT || mode == COMPAT_LOST || mode == COMPAT_FAILED;
    memcpy(W->hint_bssid16,peer,6);
    W->hint_bssid16[0] = b0;
    W->hint_chanspec16 = cs;
    strcpy(W->join_ssid,"test");
    int result = setjmp(stopped);
    if (result) return result;
    connect_test(mode != OPEN, mode != FIRMWARE && mode != OPEN && mode != NO_KEYED);
    assert(W->radio_ms16 == 29 && W->join_ms == (mode == REFUSED ? 6 : 4));
    if (mode == NO_ACK || mode == BUSY_DHCP) {
        assert(s_net.state == NET_FAILED && !W->ip_addr && !W->lease_us16 && !reads);
        assert(W->dhcp_ms && W->net_step == WIFI_NET_DHCP);
        assert(W->dhcp_phase17 == (mode == NO_ACK));
        assert(W->dhcp_txerr17 == (mode == BUSY_DHCP ? ip_frames : 0));
        return WIFI_OK;
    }
    assert(W->dhcp_ms == 20);
    assert(W->dhcp_phase17 == 2 && !W->dhcp_txerr17);
    assert(mode == READ_SLOW ? W->gateway_ms16 >= 100 : W->gateway_ms16 == 30);
    assert(W->ip_addr && W->lease_us16 == s_net_start16 + 20000);
    assert(reads == (mode != OPEN && mode != COMPAT) && W->keyed == (mode != OPEN));
    return WIFI_OK;
}
#define run_saved(mode) run(mode,0xe32a,2,true)
int main(void) {
    assert(run_saved(SOFTWARE) == WIFI_OK);
    assert(W->auth_ms16 == 18 && installs == 1 && frames == 2);
    assert(W->hint_used16 && W->connected_chanspec16 == 0xe12a);
    assert(attempts == 1 && length[0] == 52);
    assert(get32(sent[0]) == 4 && !memcmp(sent[0]+4,"test",4));
    assert(!memcmp(sent[0]+36,peer,6) && get16(sent[0]+42) == 0);
    assert(get32(sent[0]+44) == 1 && get16(sent[0]+48) == 0xd030);
    assert(get16(sent[0]+50) == 0);
    assert(run_saved(FIRMWARE) == WIFI_OK && W->auth_ms16 == 3 && !frames && !installs);
    assert(run(OPEN,0x1006,2,false) == WIFI_OK && !W->auth_ms16 && length[0] == 36);
    assert(run_saved(NO_KEYED) == WIFI_E_PSK && !W->keyed && !reads);
    puts("PASS software starts on link, firmware waits for KEYED, separate stages across TIMERUS wrap");

    assert(run_saved(DELAY_M4) == WIFI_OK && tx_polls == 4 && W->auth_ms16 == 27);
    assert(run_saved(BUSY_M2) == WIFI_E_4WAY && detail == 2 && !W->tx_eapol && !installs);
    assert(run_saved(BUSY_M4) == WIFI_E_4WAY && detail == 4 && W->tx_eapol == 1 && !installs);
    assert(run_saved(FAILED_M2) == WIFI_E_4WAY && detail == 2 && !installs);
    assert(run_saved(FAILED_M4) == WIFI_E_4WAY && detail == 4 && !installs);
    assert(run_saved(MISSING_M4) == WIFI_E_4WAY && detail == 4 && !installs && !ip_frames);
    assert(elapsed_ms16(posted_us) >= 500 && elapsed_ms16(posted_us) <= 503 && W->heartbeat);
    assert(run_saved(LOST_M4) == WIFI_E_JOIN && !installs && !W->keyed);
    assert(run_saved(INVALID_M4) == WIFI_E_PSK && !installs && !W->keyed);
    assert(run_saved(RESTART_M4) == WIFI_E_4WAY && !installs && !W->keyed);
    puts("PASS queued EAPOL, M4 TX completion ordering, bounded timeout and failure priority");

    assert(run_saved(COMPAT) == WIFI_OK && !reads && !W->hint_used16);
    assert(length[0] == 36 && !W->connected_chanspec16 && ip_frames == 2);
    assert(installs == 1 && W->auth_ms16 >= 15000);
    assert(run_saved(COMPAT_LOST) == WIFI_E_JOIN && !frames && !installs);
    assert(elapsed_ms16(join_start) < 1004 && W->heartbeat);
    assert(run_saved(COMPAT_FAILED) == WIFI_E_PSK && !frames && !installs);
    assert(elapsed_ms16(join_start) < 1004 && W->heartbeat);
    puts("PASS cold retry reproduces bounded legacy timing, link and authentication errors end it early");
    assert(run_saved(NO_ACK) == WIFI_OK && !W->ip_addr && !reads);
    assert(run_saved(BUSY_DHCP) == WIFI_OK && ip_frames == 20 && !reads);
    assert(run_saved(READ_SLOW) == WIFI_OK && W->ip_addr && !W->connected_chanspec16);
    assert(run_saved(READ_LOST) == WIFI_E_JOIN && W->ip_addr && W->dhcp_ms == 20);
    puts("PASS RX before DISCOVER, no channel query until ACK, cold retry skips optional radio commands");

    assert(run(SOFTWARE,0x1907,2,true) == WIFI_OK && get16(sent[0]+48) == 0x1009);
    assert(run(SOFTWARE,0x1006,2,true) == WIFI_OK && get16(sent[0]+48) == 0x1006);
    assert(run(SOFTWARE,0,2,true) == WIFI_OK && length[0] == 36);
    assert(run(SOFTWARE,0x1006,3,true) == WIFI_OK && length[0] == 36);
    assert(run(SOFTWARE,0x1006,2,false) == WIFI_OK && length[0] == 36);
    assert(run(SOFTWARE,0x1106,2,true) == WIFI_OK && length[0] == 36);
    assert(run_saved(REFUSED) == WIFI_OK && attempts == 2 && !W->hint_used16);
    assert(length[1] == 36 && !memcmp(sent[0],sent[1],36));
    assert(run_saved(MISSING) == WIFI_E_JOIN && attempts == 1 && W->hint_used16);
    assert(run_saved(JOIN_BUSY) == WIFI_E_JOIN && attempts == 1 && W->hint_used16);
    assert(run_saved(LINK_TIMEOUT) == WIFI_E_JOIN && attempts == 1 && W->hint_used16);
    assert(W->join_ms >= 2500 && W->join_ms < 2504);
    assert(run(LINK_TIMEOUT,0,2,true) == WIFI_E_JOIN && !W->hint_used16);
    assert(W->join_ms >= 15000 && W->join_ms < 15004);
    puts("PASS directed and generic SET_SSID, invalid hints, synchronous fallback and bounded cold retry");

    assert(run_saved(REJECTED) == WIFI_E_JOIN && !W->link_up && !frames);
    assert(run_saved(LINK_ERROR) == WIFI_E_JOIN && !W->link_up && !frames);
    assert(run_saved(LINK_LOST) == WIFI_E_JOIN && !W->link_up && !frames);
    assert(run_saved(FAILED_FRAME) == WIFI_E_PSK && !frames && !installs);
    assert(run_saved(NO_M3) == WIFI_E_4WAY && detail == 3 && !installs);
    assert(run_saved(KEY_LOST) == WIFI_E_JOIN && !W->keyed && !reads);
    assert(run_saved(CHECK_ERROR) == WIFI_E_FWERR && !W->keyed && !reads);
    for (int i=READ_FAILED; i<=BAD_DMA; ++i)
        assert(run_saved(i) == WIFI_OK && !W->connected_chanspec16);
    assert(run_saved(ROAM_READING) == WIFI_OK && !W->connected_chanspec16);
    assert(run_saved(ROAM_AFTER) == WIFI_OK && !W->connected_chanspec16);
    assert(run_saved(SAME_PEER) == WIFI_OK && W->connected_chanspec16 == 0xe12a);
    radio_poll();assert(W->result==WIFI_OK);
    event(E_DISASSOC_IND,0,0);
    radio_poll();assert(W->result==WIFI_E_JOIN && W->ip_addr);
    puts("PASS rejection, disconnect and authentication failures win, no invented channel on bad readback");
}
'''


def main():
    source = '\n'.join([
        PREAMBLE,
        section('static u32 now_us16(', '/* wifi.S enters'),
        section('static inline void put16(', '/* ---- message buffers'),
        section('#define N_IOCTLRESP ', 'static u8 *s_ioctbuf'),
        section('static bool s_link_up,', 'static ring_t s_txring'),
        'static bool in_flight[FLOWRING_DEPTH];',
        section("/* The handshake's state", 'static u32 s_rand'),
        section('static bool eapol_send(', '/* The RSN element'),
        section('#define PING_TARGET ', 'static int net_tx('),
        section('static u32 net_ms(', 'static u32 net_rnd('),
        section('#define E_SET_SSID ', 'static void handle_msg('),
        section('#define C_UP ', '/* One ioctl:'),
        DRIVER,
        section('void radio_poll(void)', 'int radio_send('),
        section('static u16 primary20_16(', '/* ---- the run '),
        'static void connect_test(bool psk, bool sw_sup) { u32 t, nl=4; int r;',
        section('associate16(nl, psk, sw_sup);', 'if (!s_txring_up) {\n            W->net_step'),
        'assert(s_txring_up);',
        section('static const net_io_t io =', 'if (W->ip_addr && s_net.gw_known && s_net.dns)'),
        '}',
        CASES,
    ])
    with TemporaryDirectory(prefix='join16-') as work:
        test = Path(work) / 'test.c'
        exe = Path(work) / 'verify'
        test.write_text(source, encoding='utf-8')
        subprocess.run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Werror', '-DNET_HOST',
                        '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I'+str(ROOT),
                        test, ROOT / 'cpu_wifi/net.c', '-o', exe], cwd=work, check=True)
        subprocess.run([exe], cwd=work, check=True)


if __name__ == '__main__':
    main()
