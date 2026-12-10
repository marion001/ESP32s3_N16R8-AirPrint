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
#elif defined(PRINTSERVER_PROFILE_HP)
#define APP_PROFILE "hp"
#elif defined(PRINTSERVER_PROFILE_CANON)
#define APP_PROFILE "canon"
#elif defined(PRINTSERVER_PROFILE_PIXMA)
#define APP_PROFILE "pixma"
#elif defined(PRINTSERVER_PROFILE_STANDARD)
#define APP_PROFILE "standard"
#else
#define APP_PROFILE "all"
#endif
