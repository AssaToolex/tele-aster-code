/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef OPENCODE_SELECT_LIB_H
#define OPENCODE_SELECT_LIB_H

#include <stddef.h>
#include <time.h>

#define MAX_SESSIONS 9
#define ID_LEN       128
#define TIME_LEN     8
#define MENU_MAX     2048
#define IP_STR_MAX   16

struct session {
    char id[ID_LEN];
    char hhmm[TIME_LEN];
    long long ts_ms;
};

struct opencode_ctx {
    char *(*http_get)(const char *url, const char *userpwd, long *out_code);
    int  (*agi_send)(const char *cmd);
    int  (*agi_read)(char *buf, size_t size);
    void (*agi_set_var)(const char *name, const char *value);
    int  (*agi_get_data)(const char *file, int timeout_ms, int maxdigits,
                         char *out, size_t outsize);
    void (*agi_verbose)(const char *msg, int level);
    void (*agi_say_digits)(const char *digits);
    void (*agi_say_number)(int number);
    time_t (*time_now)(void);
};

long long extract_ts_ms_from_json(const char *json_str);
int build_sessions_from_json(const char *body, struct session *out,
                             int max, int *count);
int build_menu_numbered(const struct session *sessions, int count,
                        char *menu, size_t menusize);
int match_session_by_number(int count, const char *digit);
int parse_get_data_result(const char *line, char *out, size_t outsize);
int validate_and_normalize_ip(const char *input, char *out, size_t outsize);
int opencode_select_run(struct opencode_ctx *ctx,
                        const char *ip, const char *password);

#endif
