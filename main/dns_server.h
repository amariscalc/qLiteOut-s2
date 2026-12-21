/*
 * dns_server.h — answer-everything DNS for the standalone AP.
 */
#pragma once

/* Start a UDP/53 responder on 0.0.0.0 that answers every A query with
 * PSPP_GW_IP and every other query type with an empty NOERROR. Runs in its
 * own low-priority task forever. */
void dns_server_start(void);