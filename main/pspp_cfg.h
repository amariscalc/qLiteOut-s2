/*
 * pspp_cfg.h — constants shared across the firmware.
 *
 * The SoftAP netif created by esp_netif_create_default_wifi_ap() defaults to
 * 192.168.4.1/24 with its DHCP server on 192.168.4.2+. Everything that needs
 * to know "the device's address" reads it from here so DNS answers, the
 * status page and documentation can never drift apart.
 */
#pragma once

/* The ESP32's own address on the AP netif (SoftAP default gateway). */
#define PSPP_GW_IP "192.168.4.1"

/* Hostnames covered by the TLS leaf SANs. Other hosts resolve here but fail
 * certificate validation client-side on this isolated AP. */
#define PSPP_HOST_UPDATE    "dwc.dl.playstation.net"
#define PSPP_HOST_PAGE      "www.playstation.com"
#define PSPP_HOST_TELEMETRY "telemetry-web.api.playstation.com"
/* SSO token refresh endpoint (answered with 400 invalid_grant). */
#define PSPP_HOST_SSO       "ca.account.sony.com"

/* Fixed HTTP path serving the optional launcher APK from flash. */
#define PSPP_APK_PATH "/launcher.apk"