"""Exercise the actual connection diagnostics with synthetic mailbox snapshots."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#include <assert.h>
#include <stdio.h>
#include "gui/wifi_timing16.h"
#include "lwipopts.h"
_Static_assert(DNS_MAX_REQUESTS == DNS_TABLE_SIZE, "lwIP DNS cleanup requires matching bounds");

int main(void){
    wifi_timing16_t d={0};
    wifi_mbox_t w={.join_req=1,.use_saved13=1,.hint_used16=1};
    unsigned start=0xffff0000u;
    snapshot16(&d,&w,start,0);
    assert(!d.available);
    w.magic=WIFI_MBOX_MAGIC;
    w.join_ms=2500;
    snapshot16(&d,&w,start,0);
    assert(d.available&&d.directed&&d.join==2500&&!d.has_ip&&!d.verified);

    /* TIMERUS rolls over, GUI samples the result after a long download.
     * The retry delay is counted exactly once. Concurrent DNS can take 0 ms. */
    w=(wifi_mbox_t){.magic=WIFI_MBOX_MAGIC,.join_req=1,.use_saved13=1,.link_up=1,
        .radio_ms16=117,.join_ms=247,.auth_ms16=64,.keyed=1,.ip_addr=1,.dhcp_ms=56,
        .gateway_ms16=25,.lease_us16=start+3333456u,.ntp_status=2,.ntp_ms16=250,
        .catalog_retries16=1,.catalog_steps16=7,.tcp_ms16=123,.tls_ms16=433,
        .catalog_ms16=1460,.verified_us16=start+5176999u,.catlen=1080,.elapsed=210000};
    snapshot16(&d,&w,start,1);
    assert(d.automatic&&d.retried&&d.fallback&&!d.directed&&d.catalog_retries==1);
    assert(d.has_ip&&d.verified&&d.ip_ms==3333&&d.ready_ms==5176);
    assert(d.radio==117&&d.join==247&&d.auth==64&&d.dhcp==56&&d.gateway==25);
    assert(d.synced==2&&d.ntp==250&&d.steps==7&&!d.dns&&d.tcp==123&&d.tls==433&&d.catalog==1460);
    w=(wifi_mbox_t){.magic=WIFI_MBOX_MAGIC};
    snapshot16(&d,&w,start,0); /* a scan cannot overwrite the report */
    assert(d.ready_ms==5176&&d.fallback);

    /* Immediate rejection of the directed request with in-place fallback.
     * Failed metadata validation must not inherit a previous success. */
    w.join_req=w.use_saved13=w.ip_addr=1;
    w.hint_chanspec16=0xd024;
    w.lease_us16=start+1000900u;
    w.catalog_steps16=1;
    w.dns_ms16=5000;
    snapshot16(&d,&w,start,0);
    assert(!d.directed&&d.fallback&&!d.retried&&d.ip_ms==1000);
    assert(!d.verified&&!d.ready_ms&&d.steps==1&&d.dns==5000);
    w=(wifi_mbox_t){.magic=WIFI_MBOX_MAGIC,.join_req=1,.keyed=1,.net_step=WIFI_NET_DHCP,
                    .done=WIFI_MBOX_DONE,.dhcp_ms=4800};
    snapshot16(&d,&w,start,0);
    assert(d.issue==JOIN_OFFER17&&d.dhcp==4800&&!d.has_ip);
    w.dhcp_phase17=1;
    snapshot16(&d,&w,start,1);
    assert(d.first_issue==JOIN_OFFER17&&d.issue==JOIN_ACK17&&d.retried);
    w.dhcp_txerr17=NET_DHCP_QUEUE_MAX;
    assert(issue17(&w)==JOIN_TX17);
    w.result=WIFI_E_JOIN;w.link_up=1;
    assert(issue17(&w)==JOIN_DOWN17);
    w.result=WIFI_OK;w.done=0;
    assert(issue17(&w)==JOIN_OK17);
    puts("PASS clock wrap, retry totals, concurrent DNS, scan preservation and failed checks");
    return 0;
}
'''

if __name__ == "__main__":
    with TemporaryDirectory() as temp:
        exe = Path(temp) / "timings"
        subprocess.run(["gcc", "-std=c11", "-Wall", "-Werror", "-O2", "-fsanitize=undefined",
                        "-fno-sanitize-recover=all", "-I", ROOT / "hw", "-I", ROOT, "-x", "c", "-", "-o", exe],
                       input=SOURCE, text=True, check=True)
        subprocess.run([exe], check=True)
