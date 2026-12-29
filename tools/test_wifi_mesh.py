# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the firmware's mesh worker with simulated ESP-IDF scan results."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run

src = (Path(__file__).resolve().parents[1]/'src/wifi.c').read_text()
worker = src[src.index('static void mesh_tick('):src.index('static void serial_task(')]
mock = r"""
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdatomic.h>
typedef unsigned TickType_t;
typedef int esp_err_t;
typedef struct {uint8_t ssid[33],bssid[6]; int rssi,authmode;} wifi_ap_record_t;
typedef struct {uint8_t *ssid;} wifi_scan_config_t;
#define ESP_OK 0
#define pdMS_TO_TICKS(t) (t)
#define ESP_LOGI(...)
#define taskENTER_CRITICAL(x)
#define taskEXIT_CRITICAL(x)
static bool mesh_switching,mesh_manual,mesh_auto=true,s_pending,s_handover,s_connected=true;
static bool s_scanning,s_configuration_pending,s_has_credentials=true,busy,ota,scanner,during;
static unsigned mesh_epoch,mesh_start,now,scans,switches;
static const char *mesh_state;
static wifi_ap_record_t cur={"Mesh",{1},-75,3},alt={"Mesh",{2},-64,3};
static unsigned xTaskGetTickCount(void){return now;}
static bool wifi_print_busy(void){return busy;}
static bool usb_printer_job_active(void){return busy;}
static bool usb_scanner_active(void){return scanner;}
static bool cloud_update_busy(void){return ota;}
static bool mesh_busy(void){return busy||ota||scanner;}
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *a){*a=cur;return 0;}
static int esp_wifi_scan_start(wifi_scan_config_t *cfg,bool block){
 assert(block&&s_scanning&&!strcmp((char*)cfg->ssid,"Mesh"));
 scans++; if(during)busy=true;return 0;
}
static int esp_wifi_scan_get_ap_num(uint16_t *n){*n=1;return 0;}
static int esp_wifi_scan_get_ap_record(wifi_ap_record_t *a){*a=alt;return 0;}
static void esp_wifi_clear_ap_list(void){}
static void esp_wifi_connect(void){}
static int esp_wifi_disconnect(void){assert(!mesh_busy());switches++;return 0;}
"""
cases = r"""
static void tick(unsigned ms){now+=ms;mesh_tick();}
static void manual(void){mesh_manual=true;tick(1);tick(800);}
int main(void) {
 cur.rssi=-72; for(int i=0;i<5;i++)tick(30000);
 assert(!scans);
 cur.rssi=-75; alt.rssi=-66;
 tick(30000);tick(89999);assert(!scans);tick(30000);assert(scans==1&&!switches);
 alt.rssi=-65;
 for(int i=0;i<9;i++)tick(30000);
 assert(scans==1);
 tick(30000);assert(switches==1);
 mesh_switching=false;mesh_epoch++;mesh_auto=false;
 tick(30000);tick(400000);assert(scans==2);
 ota=true;manual();ota=false;scanner=true;manual();scanner=false;
 busy=true;manual();busy=false;assert(scans==2);
 alt.authmode=0;manual();alt.authmode=3;alt.bssid[0]=1;manual();
 alt.bssid[0]=2;alt.ssid[0]='Z';manual();alt.ssid[0]='M';
 during=true;manual();during=false;busy=false;assert(switches==1);
 alt.rssi=-74;manual();assert(switches==2);
 tick(20000);assert(!mesh_switching);
 puts("PASS: RSSI threshold, duration, gain, cooldown, manual, busy, OTA, scanner, identity and timeout");
}
"""
with TemporaryDirectory() as tmp:
    exe=Path(tmp)/'mesh'
    run(['cc','-std=c11','-Wall','-Werror','-x','c','-','-o',str(exe)],
        input=(mock+worker+cases).encode(),check=True)
    run([exe],check=True)
