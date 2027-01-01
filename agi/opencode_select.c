/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include "opencode_select_lib.h"
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char resp_buf[512];

static int agi_send(const char *cmd)
{
    if (printf("%s\n", cmd) < 0) return -1;
    fflush(stdout);
    return 0;
}

static int agi_read(char *buf, size_t size)
{
    if (!fgets(buf, size, stdin)) return -1;
    size_t len = strlen(buf);
    while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r'))
        buf[--len] = '\0';
    return 0;
}

static void agi_set_var(const char *name, const char *value)
{
    char esc[1024];
    size_t j = 0;
    for (size_t i = 0; value[i] && j < sizeof(esc) - 3; i++) {
        if (value[i] == '"' || value[i] == '\\') esc[j++] = '\\';
        esc[j++] = value[i];
    }
    esc[j] = '\0';
    char cmd[2048];
    snprintf(cmd, sizeof(cmd), "SET VARIABLE %s \"%s\"", name, esc);
    agi_send(cmd);
    agi_read(resp_buf, sizeof(resp_buf));
}

static int agi_get_data(const char *file, int timeout_ms, int maxdigits,
                        char *out, size_t outsize)
{
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "GET DATA %s %d %d", file, timeout_ms, maxdigits);
    agi_send(cmd);
    if (agi_read(resp_buf, sizeof(resp_buf)) < 0) return -1;
    return parse_get_data_result(resp_buf, out, outsize);
}

static void agi_verbose(const char *msg, int level)
{
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "VERBOSE \"%s\" %d", msg, level);
    agi_send(cmd);
    agi_read(resp_buf, sizeof(resp_buf));
}

static void agi_say_digits(const char *digits)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "SAY DIGITS %s \"\"", digits);
    agi_send(cmd);
    agi_read(resp_buf, sizeof(resp_buf));
}

static void agi_say_number(int number)
{
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "SAY NUMBER %d \"\"", number);
    agi_send(cmd);
    agi_read(resp_buf, sizeof(resp_buf));
}

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *ud)
{
    char **buf = ud;
    size_t n = size * nmemb;
    size_t old = *buf ? strlen(*buf) : 0;
    char *nb = realloc(*buf, old + n + 1);
    if (!nb) return 0;
    *buf = nb;
    memcpy(*buf + old, ptr, n);
    (*buf)[old + n] = '\0';
    return n;
}

static char *real_http_get(const char *url, const char *userpwd,
                           long *out_code)
{
    CURL *curl = curl_easy_init();
    if (!curl) return NULL;

    char *resp = NULL;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERPWD, userpwd);
    curl_easy_setopt(curl, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

    CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);

    if (out_code) *out_code = code;
    if (rc != CURLE_OK || code < 200 || code >= 300) {
        free(resp);
        return NULL;
    }
    return resp;
}

int main(int argc, char *argv[])
{
    char line[1024];
    char ip[64] = "";
    char password[128] = "";

    while (agi_read(line, sizeof(line)) == 0) {
        if (line[0] == '\0') break;
        if (strncmp(line, "agi_arg_1:", 10) == 0) {
            char *p = line + 10;
            while (*p == ' ') p++;
            strncpy(ip, p, sizeof(ip) - 1);
        } else if (strncmp(line, "agi_arg_2:", 10) == 0) {
            char *p = line + 10;
            while (*p == ' ') p++;
            strncpy(password, p, sizeof(password) - 1);
        }
    }
    if (ip[0] == '\0' && argc > 1)
        strncpy(ip, argv[1], sizeof(ip) - 1);
    if (password[0] == '\0' && argc > 2)
        strncpy(password, argv[2], sizeof(password) - 1);

    curl_global_init(CURL_GLOBAL_DEFAULT);

    struct opencode_ctx ctx = {
        .http_get       = real_http_get,
        .agi_send       = agi_send,
        .agi_read       = agi_read,
        .agi_set_var    = agi_set_var,
        .agi_get_data   = agi_get_data,
        .agi_verbose    = agi_verbose,
        .agi_say_digits = agi_say_digits,
        .agi_say_number = agi_say_number,
        .time_now       = NULL,
    };

    int rc = opencode_select_run(&ctx, ip, password);
    curl_global_cleanup();
    return rc == 0 ? 0 : 1;
}
