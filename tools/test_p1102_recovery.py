# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production USB recovery functions against a mock USB host."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

src = (Path(__file__).resolve().parents[1]/'src/usb_printer.c').read_text(encoding='utf8')
defs = src[src.index('static atomic_uint p1102_pid;'):src.index('\n}', src.index('bool usb_wait_p1102(void)'))+2]
service = src[src.index('static bool recovery_blocked(void)'):src.index('static void open_device(')]
service += '''static void nonprinter(uint8_t addr, unsigned vid, unsigned pid) {
    struct {unsigned vid,pid;} info={vid,pid};
    ''' + src[src.index('bool hp_model ='):src.index('    info.bidirectional', src.index('bool hp_model ='))] + '}\n'
service += src[src.index('static void poll_hp_idle('):src.index('static void client_task(void *arg)')]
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
#define RECOVERY_FAILED 4
#define xSemaphoreTake(...) ((void)0)
#define xSemaphoreGive(...) ((void)0)
#define find_printer_interface(...) false
#define usb_host_device_close(...) ((void)0)
static int probe_error, control_error, list_error;
#define ctrl_request(a,b,c,d,e,f,g) ((void)(g), control_error)
static struct { bool job_active, scan_active, gone; void *dev; uint8_t pending_addr; atomic_int recovery, ctrl_inflight, out_inflight; } s_p;
static unsigned now, probes, disabled, enabled, fail_enable, connection_at;
static bool connected, occupied, updating;
static TickType_t xTaskGetTickCount(void) { return now; }
static void vTaskDelay(unsigned ms) { now+=ms; if(connection_at && now>=connection_at) connected=true; }
static bool cloud_update_busy(void) { return updating; }
static bool wifi_setup_pending(void) { return false; }
static bool usb_printer_connected(void) { return connected; }
static bool usb_printer_recovering(void) { return false; }
static int usb_printer_port_status(uint8_t *status) { ++probes; *status=24; return probe_error; }
static int usb_host_device_addr_list_fill(int n,uint8_t *a,int *count) {
    assert(n==1 && a); *a=2; *count=occupied; return list_error;
}
static int usb_host_lib_set_root_port_power(bool on) {
    if(on) { ++enabled; return enabled<=fail_enable; }
    ++disabled; return 0;
}
"""
tests = r"""
int main(void) {
    now=60000; service_reconnect(); assert(!disabled);
    reconnect_armed=true; detached_at=now;
    now+=2999; service_reconnect(); assert(!disabled);
    now++; s_p.job_active=true; service_reconnect(); s_p.job_active=false;
    s_p.pending_addr=2; service_reconnect(); s_p.pending_addr=0;
    updating=true; service_reconnect(); updating=false;
    s_p.scan_active=true; service_reconnect(); s_p.scan_active=false;
    s_p.recovery=1; service_reconnect(); s_p.recovery=0;
    s_p.out_inflight=1; service_reconnect(); s_p.out_inflight=0;
    assert(!disabled);
    service_reconnect(); assert(disabled==1);
    now+=299; service_reconnect(); assert(!enabled);
    fail_enable=1; now++; service_reconnect(); assert(port_off);
    now+=300; service_reconnect(); assert(enabled==2 && !port_off);
    for(;now<=125000;now+=50) {
        service_reconnect(); assert(disabled==1+(now-63000>=32000)+(now-63000>=62000));
    }
    now+=300; service_reconnect(); assert(!port_off);
    now+=30000; list_error=1; service_reconnect(); assert(disabled==3);
    now+=2000; list_error=0; occupied=true; service_reconnect();
    assert(s_p.pending_addr==2 && disabled==3); s_p.pending_addr=0;
    nonprinter(2,0x03f0,0x002a);
    now+=18000; service_reconnect(); assert(!s_p.pending_addr);
    now+=2000; service_reconnect(); assert(s_p.pending_addr==2);
    s_p.pending_addr=0; nonprinter(2,1,0x002a);
    assert(!reconnect_armed && !smart_pending && disabled==3);
    nonprinter(2,0x03f0,0x092a); now+=20000; nonprinter(2,0x03f0,0x092a);
    assert(disabled==4); now+=300; service_reconnect();
    connected=true; reconnect_armed=true; service_reconnect(); assert(!probes);
    p1102_pid=0x002a;
    s_p.job_active=true; service_reconnect(); assert(!probes);
    s_p.job_active=false; service_reconnect(); service_reconnect(); assert(probes==1);
    probe_error=2;
    for(int i=0;i<3;i++){ now+=60000; service_reconnect(); assert(!s_p.gone); }
    control_error=2; now+=60000; service_reconnect(); assert(s_p.gone);
    s_p.gone=false; connected=false;
    unsigned start=now;
    assert(!usb_wait_p1102() && now-start==30000);
    p1102_pid=0x092a; connection_at=now+1500;
    assert(usb_wait_p1102() && now==connection_at && !usb_p1102_missing());
    puts("PASS shared USB, Smart Install, P1102/P1102w: poll, busy, pending, occupied, OTA, retry, timeout and reconnect");
}
"""
with TemporaryDirectory() as tmp:
    exe = Path(tmp)/'p1102'
    run(['cc','-std=c11','-Wall','-Werror','-x','c','-','-o',str(exe)],
        input=(mock+defs+'\n'+service+tests).encode(),check=True)
    run([exe],check=True)
