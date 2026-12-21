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
static u8 sent[2][52];
static bool s_scan_done, s_txring_up, s_net_up;
static u32 s_scan_status;
static net_t s_net;
static struct { u32 len, pktid; } s_ioctl;
enum scenario {
    SOFTWARE, FIRMWARE, OPEN, REFUSED, MISSING, LINK_TIMEOUT, REJECTED,
    LINK_LOST, KEY_LOST, FAILED_FRAME, NO_M3, NO_KEYED, CHECK_ERROR,
    READ_FAILED, READ_SHORT, READ_INVALID, BAD_DMA, JOIN_BUSY,
    LINK_ERROR, ROAM_READING, ROAM_AFTER, SAME_PEER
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
        assert(frames == 2);
        ++installs;
        udelay(3000);
        if (scenario == KEY_LOST) event(E_DEAUTH_IND,0,0);
        return scenario == CHECK_ERROR ? 7 : 0;
    }
    assert(cmd == C_SET_SSID && attempts < 2 && len <= sizeof(sent[0]));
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
    assert(timeout <= 100 && s_net.tries == 1 && W->keyed);
    ++reads;
    s_ioctl.len = scenario == READ_SHORT ? 2 : 4;
    s_ioctl.pktid = scenario == BAD_DMA ? 0 : PKT_IOCTLRESP;
    if (scenario == ROAM_READING) event(E_LINK,E_FLAG_LINK,0);
    put32(buf,scenario == READ_INVALID ? 0xffff : 0xe12a);
    return scenario == READ_FAILED ? -1 : 0;
}
static void fetch_assoc_rsn(void) { udelay(3000); }
static int flowring_create(const u8 *peer) { s_txring_up = true; udelay(4000); return 0; }
static u8 s_rsn[1], kRsnIe[1];
static u32 s_rsn_len;
static void eapol_send(u16 flags, const u8 *nonce, const u8 *ie, u32 n, bool mic) {
    assert(mic && s_txring_up && !s_join_failed && !s_hs.failed);
    assert(!!(flags & KEY_INFO_SECURE) == (frames == 1));
    ++frames;
}
static int net_tx(void *ctx, const u8 *mac, u16 type, const u8 *body, u32 len) {
    assert(s_net_up && (W->keyed || scenario == OPEN));
    return 0;
}
static u32 net_rnd(void *ctx) { return 42; }

static void poll_d2h(void) {
    udelay(2000); /* real processing cost besides the poll-loop udelay */
    if (s_net_up) {
        if (!s_net.dhcp_phase && (scenario == ROAM_AFTER || scenario == SAME_PEER))
            event(E_LINK,E_FLAG_LINK,0);
        if (net_ms(0) >= 20 && !s_net.dhcp_phase) {
            s_net.state = NET_BOUND;
            s_net.dhcp_phase = 2;
            s_net.dhcp_ms = net_ms(0) - s_net.dhcp_t0;
            s_net.ip = 1;
            s_net.gw = 2;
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
    } else if (scenario == FAILED_FRAME) {
        s_hs.failed = true;
    } else if (frames == 1 && scenario != NO_M3) {
        s_hs.m4_pending = true;
    }
}
'''

CASES = r'''
static int run(enum scenario mode, u32 cs, u8 b0, bool saved) {
    memset(W,0,sizeof(*W));
    memset(&s_hs,0,sizeof(s_hs));
    s_link_up = s_keyed = s_join_failed = s_txring_up = s_net_up = s_peer_changed16 = false;
    detail = attempts = frames = installs = reads = 0;
    s_radio_start16 = UINT32_MAX - 34000;
    clock_us = s_radio_start16 + 29000;
    scenario = mode;
    W->use_saved13 = saved;
    memcpy(W->hint_bssid16,peer,6);
    W->hint_bssid16[0] = b0;
    W->hint_chanspec16 = cs;
    strcpy(W->join_ssid,"test");
    int result = setjmp(stopped);
    if (result) return result;
    connect_test(mode != OPEN, mode != FIRMWARE && mode != OPEN && mode != NO_KEYED);
    assert(W->radio_ms16 == 29 && W->join_ms == (mode == REFUSED ? 6 : 4));
    assert(W->dhcp_ms == 20 && W->gateway_ms16 == 30);
    assert(W->ip_addr && W->lease_us16 == s_net_start16 + 20000);
    assert(reads == (mode != OPEN) && W->keyed == (mode != OPEN));
    return WIFI_OK;
}
#define run_saved(mode) run(mode,0xe32a,2,true)
int main(void) {
    assert(run_saved(SOFTWARE) == WIFI_OK);
    assert(W->auth_ms16 == 15 && installs == 1 && frames == 2);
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
        section('static bool s_link_up,', '/* The flow ring:'),
        section("/* The handshake's state", 'static u32 s_rand'),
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
        section('static const net_io_t io =', 'W->ip_addr = net_bound15'),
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
