/*
 * ps5-native-app-boilerplate - libcurl support for PS5 native titles.
 * Copyright (C) 2026 BlackBearReloaded
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * PacBrew's libcurl (with OpenSSL, zlib, zstd and libpsl) links into a native
 * title, but needs console_curl.c beside it to run:
 *
 *   - getaddrinfo and friends on the system resolver (the SDK's stubs import
 *     them from a module a native title does not load: a call jumps to 0);
 *   - small stand-ins for libc functions the archives ask for;
 *   - an fcntl wrapper that answers curl's socket calls, which the console's
 *     libc refuses in a sandboxed title. Link with --wrap=fcntl:
 *     APP_WRAP_SYMBOLS += fcntl in the Makefile;
 *   - the path of the console's certificate list, for CURLOPT_CAINFO.
 *
 * In the Makefile: PACBREW_PACKAGES += libcurl and APP_WRAP_SYMBOLS += fcntl.
 * Call console_curl_setup() on every handle. See docs/UPDATE_CHECK.md.
 */

#ifndef CONSOLE_CURL_H
#define CONSOLE_CURL_H

#include <curl/curl.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* What every curl handle needs on the console; call it after curl_easy_init():
     *   CURLOPT_NOSIGNAL          no signals on the console;
     *   CURLOPT_CAINFO            console_curl_ca_file();
     *   CURLOPT_SOCKOPTFUNCTION   makes each socket non-blocking with the console's SO_NBIO
     *                             option. Without it a socket can stay blocking, and a finished
     *                             request then waits until the server closes the connection.
     * An app that needs its own CURLOPT_SOCKOPTFUNCTION calls console_curl_nonblocking() in it. */
    void console_curl_setup(CURL *easy);

    /* Process-local resolver preference. Default: system resolver (0).
     * NanoDNS (1) sends IPv4 A queries to 127.0.0.1:53, with no silent fallback.
     * Atomic selection; affects subsequent lookups, not an already running request. */
    void console_curl_set_nanodns(int enabled);
    int console_curl_nanodns(void);

    /* Sets SO_NBIO on a socket. 0 on success. */
    int console_curl_nonblocking(int socket);

    /* The console's certificate authorities as a PEM file OpenSSL reads, for
     * CURLOPT_CAINFO: /system/common/cert/CA_LIST.cer with filesystem access
     * (elevated), /<sandbox word>/common/cert/CA_LIST.cer in the sandbox.
     * Checked again on every call, so it follows a change of root. */
    const char *console_curl_ca_file(void);

#ifdef __cplusplus
}
#endif

#endif /* CONSOLE_CURL_H */
