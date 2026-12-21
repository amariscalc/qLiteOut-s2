/*
 * app_main.c — PS Portal jailbreak device entry point.
 *
 * Boot order:
 *   1. Standalone SoftAP (SSID PSPortalJailbreak, 192.168.4.1 + DHCP).
 *   2. Answer-everything DNS on :53 so every hostname lands on the device,
 *      plus an SNTP responder on :123 (the network screens wait on it).
 *   3. The launcher APK partition (mmap; absent partition is fine).
 *   4. HTTP :80 + HTTPS :443 with the exploit page and forged update offer.
 *
 * After this the device just waits. The Portal, once connected to the AP and
 * checking for a system update, is walked through the verified jailbreak
 * chain by the embedded page (see www/index.html and README.md).
 */
#include "esp_log.h"

#include "wifi_ap.h"
#include "dns_server.h"
#include "ntp_server.h"
#include "apk_store.h"
#include "http_server.h"

static const char *TAG = "pspp";

void app_main(void)
{
    ESP_LOGI(TAG, "PS Portal jailbreak device booting");

    wifi_ap_start();
    dns_server_start();
    ntp_server_start();
    apk_store_init();
    http_server_start();

    ESP_LOGI(TAG, "ready — join '%s', then run the jailbreak from the "
                  "Portal's System Software Update screen",
             CONFIG_PSPP_AP_SSID);
}