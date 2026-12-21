/*
 * http_server.h — the jailbreak web surface.
 */
#pragma once

/* Start both HTTP endpoints with the shared dispatch handler:
 *   - plain HTTP on :80
 *   - TLS on :443 using the statically generated eMudhra-chained leaf
 *     (certs/ from tools/make_certs.py, embedded by make_web_content.py).
 * Blocks until both servers are up. Aborts on error. */
void http_server_start(void);