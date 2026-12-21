/*
 * dns_server.c — minimal answer-everything DNS responder.
 *
 * With no upstream, the only useful answer is "everything is us": every A
 * query returns PSPP_GW_IP so the Portal's requests for dwc.dl.playstation.net,
 * www.playstation.com and the connectivity probes all land on this device.
 * Non-A queries (AAAA above all) get an empty NOERROR — answering AAAA with
 * the v4 address would send clients to a server that cannot speak IPv6.
 *
 * The response never sets TC, so no client ever needs to fall back to TCP/53;
 * UDP alone is sufficient. Queries larger than 512 bytes are answered with a
 * truncated-format reply only if they fit; anything malformed is dropped.
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "esp_log.h"

#include "dns_server.h"
#include "pspp_cfg.h"

static const char *TAG = "dns";

#define DNS_PORT 53
#define DNS_MAX_MSG 512
#define DNS_TTL 300

#define QTYPE_A 1
#define QTYPE_AAAA 28

/* Parse the first question's QTYPE from a wire-format query.
 * Returns the qtype, or -1 on anything malformed. */
static int query_qtype(const uint8_t *msg, int len)
{
    if (len < 12) {
        return -1;
    }
    int i = 12;
    /* Skip QNAME: label-length-prefixed labels until the zero root label. */
    for (;;) {
        if (i >= len) {
            return -1;
        }
        uint8_t l = msg[i];
        if (l == 0) {
            i++; /* root label */
            break;
        }
        if ((l & 0xC0) != 0) {
            return -1; /* compression pointer in a question name: not ours to parse */
        }
        i += 1 + l;
        if (i > len) {
            return -1;
        }
    }
    if (i + 4 > len) {
        return -1; /* need QTYPE + QCLASS */
    }
    return (msg[i] << 8) | msg[i + 1];
}

static void dns_task(void *arg)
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
    listen_addr.sin_port = htons(DNS_PORT);
    if (bind(sock, (struct sockaddr *)&listen_addr, sizeof(listen_addr)) != 0) {
        ESP_LOGE(TAG, "bind :%d failed", DNS_PORT);
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    uint8_t req[DNS_MAX_MSG];
    uint8_t resp[DNS_MAX_MSG];

    for (;;) {
        struct sockaddr_in peer;
        socklen_t peer_len = sizeof(peer);
        int n = recvfrom(sock, req, sizeof(req), 0,
                         (struct sockaddr *)&peer, &peer_len);
        if (n < 12) {
            continue;
        }

        int qtype = query_qtype(req, n);
        if (qtype < 0) {
            continue;
        }

        /* Response header: copy the ID, set QR+RD(echo)+RA+NOERROR. */
        memcpy(resp, req, 2);                 /* ID */
        resp[2] = (req[2] & 0x01) | 0x80;     /* RD echo + QR */
        resp[3] = 0x80;                       /* RA, RCODE=0 */
        resp[4] = 0x00; resp[5] = 0x01;       /* QDCOUNT = 1 */
        int answers = (qtype == QTYPE_A) ? 1 : 0;
        resp[6] = (uint8_t)answers; resp[7] = 0x00; /* ANCOUNT */
        resp[8] = 0; resp[9] = 0;             /* NSCOUNT */
        resp[10] = 0; resp[11] = 0;           /* ARCOUNT */

        int out = 12;
        /* Echo the whole question section verbatim (name + qtype + qclass). */
        int qend = -1;
        for (int i = 12; i < n - 3; i++) {
            if (req[i] == 0) {
                qend = i + 1;
                break;
            }
            uint8_t l = req[i];
            if ((l & 0xC0) != 0) {
                qend = i + 2; /* shouldn't happen (we rejected those), be safe */
                break;
            }
            /* Skip label bytes; loop bound keeps us in the buffer. */
            i += l;
        }
        if (qend < 0 || qend + 4 > n) {
            continue;
        }
        memcpy(resp + out, req + 12, qend - 12 + 4);
        out += qend - 12 + 4;

        if (answers) {
            static const uint8_t a_rr[] = {
                0xC0, 0x0C,                   /* name = compression ptr to question */
                0x00, 0x01,                   /* TYPE A */
                0x00, 0x01,                   /* CLASS IN */
                0x00, 0x00, 0x01, 0x2C,       /* TTL 300 */
                0x00, 0x04,                   /* RDLENGTH 4 */
                192, 168, 4, 1,               /* RDATA = PSPP_GW_IP */
            };
            memcpy(resp + out, a_rr, sizeof(a_rr));
            out += sizeof(a_rr);
        }

        sendto(sock, resp, out, 0, (struct sockaddr *)&peer, peer_len);
        ESP_LOGD(TAG, "qtype=%d -> %s", qtype,
                 (qtype == QTYPE_A) ? PSPP_GW_IP : "NOERROR");
    }
}

void dns_server_start(void)
{
    xTaskCreate(dns_task, "dns", 4096, NULL, configMAX_PRIORITIES - 3, NULL);
    ESP_LOGI(TAG, "DNS responder on :53, A queries -> " PSPP_GW_IP);
}