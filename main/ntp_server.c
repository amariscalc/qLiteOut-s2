/*
 * ntp_server.c — minimal SNTP responder on UDP :123.
 *
 * The Portal resolves pool.ntp.org at connect time and the network screens
 * evidently wait on the answer: an applicationerror on 'settings:network'
 * fires ~24 s after the query — the NTP client timeout window — and the
 * app then bounces to the connection-setup wizard. With no listener the
 * query died in silence (and lwIP answers with ICMP port-unreachable).
 *
 * There is no upstream and no RTC, so the reply carries a fixed epoch —
 * NTP_BASE_1900, 2026-12-21 00:00:00 UTC — plus this board's uptime. The
 * Portal's own clock is already correct (RTC keeps across reboots and it
 * was online before); this answer only has to exist and stay plausible,
 * which a build-time epoch plus oscillator drift does for the hours a
 * jailbreak session lasts. Re-flashing resets it to the new build date.
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "esp_log.h"

#include "ntp_server.h"

static const char *TAG = "ntp";

#define NTP_PORT 123
#define NTP_MSG_LEN 48

/* Seconds between the NTP epoch (1900-01-01) and 2026-12-21 00:00:00 UTC.
 * 2208988800 = the 25567 days from 1900 to 1970 (1900 is not a leap year)
 * in seconds; 1797811200 = unix seconds of 2026-12-21T00:00:00Z. Update
 * the second constant if a firmware generation ever runs for weeks. */
#define NTP_BASE_1900 (2208988800ULL + 1797811200ULL)

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void ntp_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket failed: %d", sock);
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in listen_addr = {0};
    listen_addr.sin_family = AF_INET;
    listen_addr.sin_addr.s_addr = INADDR_ANY;
    listen_addr.sin_port = htons(NTP_PORT);
    if (bind(sock, (struct sockaddr *)&listen_addr, sizeof(listen_addr)) != 0) {
        ESP_LOGE(TAG, "bind :%d failed", NTP_PORT);
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    uint8_t req[NTP_MSG_LEN];
    uint8_t resp[NTP_MSG_LEN];

    for (;;) {
        struct sockaddr_in peer;
        socklen_t peer_len = sizeof(peer);
        int n = recvfrom(sock, req, sizeof(req), 0,
                         (struct sockaddr *)&peer, &peer_len);
        if (n < NTP_MSG_LEN) {
            continue;
        }
        if ((req[0] & 0x07) != 3) {
            continue; /* not a client (mode 3) request */
        }

        uint32_t now = (uint32_t)(NTP_BASE_1900 +
                                  (uint64_t)(esp_timer_get_time() / 1000000));

        memset(resp, 0, sizeof(resp));
        resp[0] = 0x24;        /* LI=0, VN=4, mode=4 (server) */
        resp[1] = 2;           /* stratum: secondary reference */
        resp[2] = req[2];      /* echo the client's poll interval */
        resp[3] = 0xDA;        /* precision: -38 (~380 us), crystal-like */
        put_u32(resp + 8, 100);   /* root dispersion ~1.5 ms */
        /* ref id and the fraction halves of the timestamps stay zero:
         * stratum 2 with a zero ref id is a plain local answer, not a
         * kiss-o'-death code. */
        put_u32(resp + 16, now);          /* reference timestamp, secs */
        memcpy(resp + 32, req + 40, 4);   /* originate = client transmit */
        put_u32(resp + 36, now);          /* receive timestamp */
        put_u32(resp + 40, now);          /* transmit timestamp */

        sendto(sock, resp, sizeof(resp), 0,
               (struct sockaddr *)&peer, peer_len);
        ESP_LOGD(TAG, "req from %d.%d.%d.%d -> reply (uptime %llus)",
                 peer.sin_addr.s_addr & 0xFF,
                 (peer.sin_addr.s_addr >> 8) & 0xFF,
                 (peer.sin_addr.s_addr >> 16) & 0xFF,
                 (peer.sin_addr.s_addr >> 24) & 0xFF,
                 (long long)(esp_timer_get_time() / 1000000));
    }
}

void ntp_server_start(void)
{
    xTaskCreate(ntp_task, "ntp", 4096, NULL, configMAX_PRIORITIES - 3, NULL);
    ESP_LOGI(TAG, "NTP responder on :123");
}