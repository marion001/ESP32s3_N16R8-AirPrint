#pragma once
#include "local_config.h"
#define APP_BRAND "AirPrint ESP"
#define APP_AP_PREFIX "AirPrint-ESP"
// Temporary setup hotspot only; this shared default is not administrator
// authentication.
#define APP_SETUP_IP "192.168.4.1"
#define APP_CLOUD_BASE FIRMWARE_UPDATE_BASE_URL
#if defined(PRINTSERVER_PROFILE_HP_P1008)
#define APP_PROFILE "hp_p1008"
#define APP_MODEL "p1008"
#define APP_OTA_PATH "firmware/hp/p1008/"
#elif defined(PRINTSERVER_PROFILE_HP)
#define APP_PROFILE "hp"
#define APP_MODEL "p1006"
#define APP_OTA_PATH "firmware/hp/p1006/"
#elif defined(PRINTSERVER_PROFILE_CANON)
#define APP_PROFILE "canon"
#define APP_MODEL "lbp2900"
#define APP_OTA_PATH "firmware/canon/lbp2900/"
#elif defined(PRINTSERVER_PROFILE_PIXMA)
#define APP_PROFILE "pixma"
#define APP_MODEL "pixma"
#define APP_OTA_PATH "firmware/canon/pixma/"
#elif defined(PRINTSERVER_PROFILE_STANDARD)
#define APP_PROFILE "standard"
#define APP_MODEL "generic"
#define APP_OTA_PATH "firmware/standard/generic/"
#elif defined(PRINTSERVER_PROFILE_THERMAL)
#define APP_PROFILE "thermal"
#define APP_MODEL "tspl-escpos"
#define APP_OTA_PATH "firmware/thermal/tspl-escpos/"
#else
#define APP_PROFILE "all"
#define APP_MODEL "universal"
#define APP_OTA_PATH "firmware/all/universal/"
#endif
