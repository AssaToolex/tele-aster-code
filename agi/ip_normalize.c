/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include "opencode_select_lib.h"
#include <stdio.h>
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

int main(int argc, char *argv[])
{
    char line[1024];
    char raw_ip[64] = "";

    while (agi_read(line, sizeof(line)) == 0) {
        if (line[0] == '\0') break;
        if (strncmp(line, "agi_arg_1:", 10) == 0) {
            char *p = line + 10;
            while (*p == ' ') p++;
            strncpy(raw_ip, p, sizeof(raw_ip) - 1);
        }
    }
    if (raw_ip[0] == '\0' && argc > 1)
        strncpy(raw_ip, argv[1], sizeof(raw_ip) - 1);

    char normalized[IP_STR_MAX];
    if (validate_and_normalize_ip(raw_ip, normalized, sizeof(normalized)) != 0) {
        agi_set_var("NORMALIZED_IP", "");
        agi_set_var("IP_ERROR", "invalid ip format");
        return 0;
    }

    agi_set_var("NORMALIZED_IP", normalized);
    agi_set_var("IP_ERROR", "");
    return 0;
}
