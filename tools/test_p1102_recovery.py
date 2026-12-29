# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production P1102 recovery functions against a mock USB host."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

src = (Path(__file__).resolve().parents[1]/'src/usb_printer.c').read_text(encoding='utf8')
defs = src[src.index('static atomic_uint p1102_pid;'):src.index('\n}', src.index('bool usb_wait_p1102(void)'))+2]
service = src[src.index('static void service_p1102(void)'):src.index('static void client_task(void *arg)')]
mock = r"""
#include <stdint.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
typedef uint32_t TickType_t;
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 1
#define RECOVERY_IDLE 0
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define pdMS_TO_TICKS(ms) (ms)
static struct { bool job_active, pending_addr, gone, dev; atomic_int recovery; } s_p;
static unsigned now, probes, disabled, enabled, fail_enable, connection_at;
static bool connected, occupied, updating;
static TickType_t xTaskGetTickCount(void) { return now; }
static void vTaskDelay(unsigned ms) { now+=ms; if(connection_at && now>=connection_at) connected=true; }
static bool cloud_update_busy(void) { return updating; }
static bool wifi_setup_pending(void) { return false; }
static bool usb_printer_connected(void) { return connected; }
static bool usb_printer_recovering(void) { return false; }
static int usb_printer_port_status(uint8_t *status) { ++probes; *status=24; return 0; }
static int usb_host_device_addr_list_fill(int n,uint8_t *a,int *count) {
    assert(n==1 && a); *count=occupied; return 0;
}
static int usb_host_lib_set_root_port_power(bool on) {
    if(on) { ++enabled; return enabled<=fail_enable; }
    ++disabled; return 0;
}
"""
tests = r"""
int main(void) {
    now=60000; connected=true; service_p1102(); assert(!probes);
    p1102_pid=0x002a;
    s_p.job_active=true; service_p1102(); assert(!probes);
    s_p.job_active=false; service_p1102(); service_p1102(); assert(probes==1);
    connected=false; hp_detached_at=now; p1102_retry=true;
    now+=2999; service_p1102(); assert(!disabled);
    now++; occupied=true; service_p1102(); assert(!disabled);
    occupied=false; p1102_retry=true; s_p.pending_addr=true;
    service_p1102(); assert(!disabled);
    s_p.pending_addr=false; updating=true; service_p1102(); assert(!disabled);
    updating=false; service_p1102(); assert(disabled==1);
    now+=299; service_p1102(); assert(!enabled);
    fail_enable=1; now++; service_p1102(); assert(hp_port_off);
    now+=300; service_p1102(); assert(enabled==2 && !hp_port_off);
    p1102_retry=true; service_p1102(); assert(disabled==1);
    now+=15000; service_p1102(); assert(disabled==2);
    now+=300; service_p1102(); assert(!hp_port_off);
    unsigned start=now;
    assert(!usb_wait_p1102() && now-start==30000);
    p1102_pid=0x092a; connection_at=now+1500;
    assert(usb_wait_p1102() && now==connection_at && !usb_p1102_missing());
    puts("PASS P1102/P1102w: poll, busy, pending, occupied, OTA, retry, timeout and reconnect");
}
"""
with TemporaryDirectory() as tmp:
    exe = Path(tmp)/'p1102'
    run(['cc','-std=c11','-Wall','-Werror','-x','c','-','-o',str(exe)],
        input=(mock+defs+'\n'+service+tests).encode(),check=True)
    run([exe],check=True)
