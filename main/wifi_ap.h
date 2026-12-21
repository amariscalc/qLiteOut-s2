/*
 * wifi_ap.h — standalone SoftAP for the jailbreak device.
 */
#pragma once

/* Bring up NVS, the default event loop, the AP netif (192.168.4.1 + DHCP
 * server) and the SoftAP itself. Blocks until the AP started event fires.
 * Aborts on error: a jailbreak device with no network is useless. */
void wifi_ap_start(void);