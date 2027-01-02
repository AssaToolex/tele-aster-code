/* SPDX-License-Identifier: GPL-2.0-only */
#include "opencode_select_lib.h"

#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

static json_t *get_array(json_t *root)
{
    if (json_is_array(root)) return root;
    if (!json_is_object(root)) return NULL;
    const char *keys[] = { "data", "sessions", "items", "results", NULL };
    for (int i = 0; keys[i]; i++) {
        json_t *arr = json_object_get(root, keys[i]);
        if (arr && json_is_array(arr)) return arr;
    }
    return NULL;
}

static long long extract_ts_ms_obj(json_t *obj)
{
    const char *keys[] = {
        "updated_at", "updated", "created_at", "created",
        "last_activity", "modified_at", NULL
    };
    for (int i = 0; keys[i]; i++) {
        json_t *t = json_object_get(obj, keys[i]);
        if (!t) continue;
        if (json_is_integer(t)) {
            long long v = json_integer_value(t);
            if (v > 946684800LL && v < 4102444800LL) v *= 1000;
            return v;
        }
        if (json_is_string(t)) {
            const char *s = json_string_value(t);
            struct tm tm;
            memset(&tm, 0, sizeof(tm));
            char sep = 0;
            if (sscanf(s, "%d-%d-%d%c%d:%d:%d",
                       &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
                       &sep, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) == 7 &&
                (sep == 'T' || sep == ' ')) {
                tm.tm_year -= 1900;
                tm.tm_mon -= 1;
                tm.tm_isdst = -1;
                return (long long)mktime(&tm) * 1000;
            }
        }
    }
    return 0;
}

static const char *extract_id_obj(json_t *obj)
{
    const char *keys[] = { "id", "session_id", "sessionId", "sid", NULL };
    for (int i = 0; keys[i]; i++) {
        json_t *v = json_object_get(obj, keys[i]);
        if (v && json_is_string(v)) return json_string_value(v);
    }
    return NULL;
}

long long extract_ts_ms_from_json(const char *json_str)
{
    if (!json_str) return -1;
    json_error_t err;
    json_t *obj = json_loads(json_str, 0, &err);
    if (!obj) return -1;
    long long r = extract_ts_ms_obj(obj);
    json_decref(obj);
    return r;
}

int build_sessions_from_json(const char *body, struct session *out,
                             int max, int *count)
{
    if (!body || !out || !count || max <= 0) return -1;
    *count = 0;

    json_error_t err;
    json_t *root = json_loads(body, 0, &err);
    if (!root) return -1;

    json_t *arr = get_array(root);
    if (!arr) { json_decref(root); return -1; }

    size_t idx;
    json_t *entry;
    json_array_foreach(arr, idx, entry) {
        if (*count >= max) break;
        if (!json_is_object(entry)) continue;

        const char *id = extract_id_obj(entry);
        if (!id || !id[0]) continue;

        long long ts_ms = extract_ts_ms_obj(entry);
        time_t t = (time_t)(ts_ms / 1000);
        struct tm lt;
        localtime_r(&t, &lt);
        char hhmm[TIME_LEN];
        strftime(hhmm, sizeof(hhmm), "%H%M", &lt);

        struct session *s = &out[*count];
        strncpy(s->id, id, ID_LEN - 1);
        s->id[ID_LEN - 1] = '\0';
        strncpy(s->hhmm, hhmm, TIME_LEN - 1);
        s->hhmm[TIME_LEN - 1] = '\0';
        s->ts_ms = ts_ms;
        (*count)++;
    }
    json_decref(root);
    return 0;
}

int build_menu_numbered(const struct session *sessions, int count,
                        char *menu, size_t menusize)
{
    if (!menu || menusize == 0) return -1;
    menu[0] = '\0';
    size_t off = 0;
    for (int i = 0; i < count && i < MAX_SESSIONS; i++) {
        int n = snprintf(menu + off, menusize - off, "%s%d=%s",
                         i > 0 ? ";" : "", i + 1, sessions[i].id);
        if (n < 0 || (size_t)n >= menusize - off) return -1;
        off += (size_t)n;
    }
    return 0;
}

int match_session_by_number(int count, const char *digit)
{
    if (!digit || strlen(digit) != 1) return -1;
    if (digit[0] < '1' || digit[0] > '9') return -1;
    int num = digit[0] - '0';
    if (num > count) return -1;
    return num - 1;
}

int parse_get_data_result(const char *line, char *out, size_t outsize)
{
    if (!line || !out || outsize == 0) return -1;
    out[0] = '\0';

    const char *p = strstr(line, "result=");
    if (!p) return -1;
    p += 7;

    size_t i = 0;
    while (*p && *p != ' ' && *p != '(' && *p != '\r' && *p != '\n'
           && i < outsize - 1) {
        out[i++] = *p++;
    }
    out[i] = '\0';

    if (strcmp(out, "-1") == 0) return -1;
    return 0;
}

int validate_and_normalize_ip(const char *input, char *out, size_t outsize)
{
    if (!input || !out || outsize < IP_STR_MAX) return -1;

    int octets[4] = { 0, 0, 0, 0 };
    int idx = 0;
    int digits = 0;
    int value = 0;

    const char *p = input;
    while (*p) {
        char c = *p;
        if (c >= '0' && c <= '9') {
            if (digits >= 3) return -1;
            value = value * 10 + (c - '0');
            digits++;
            if (value > 255) return -1;
        } else if (c == '*' || c == '.') {
            if (digits == 0) return -1;
            if (idx >= 4) return -1;
            octets[idx++] = value;
            value = 0;
            digits = 0;
        } else {
            return -1;
        }
        p++;
    }
    if (digits == 0) return -1;
    if (idx != 3) return -1;
    octets[3] = value;

    int n = snprintf(out, outsize, "%d.%d.%d.%d",
                     octets[0], octets[1], octets[2], octets[3]);
    if (n < 0 || (size_t)n >= outsize) return -1;
    return 0;
}

static void set_err(struct opencode_ctx *ctx, const char *reason)
{
    ctx->agi_verbose(reason, 1);
    ctx->agi_set_var("SESSION_ERROR", reason);
    ctx->agi_set_var("SESSION_ID", "");
}

int opencode_select_run(struct opencode_ctx *ctx,
                        const char *ip, const char *password)
{
    if (!ctx || !ctx->http_get || !ctx->agi_set_var ||
        !ctx->agi_verbose || !ctx->agi_get_data || !ctx->agi_say_digits)
        return -1;

    if (!ip || !ip[0]) {
        set_err(ctx, "opencode_select: no IP given");
        return 0;
    }
    if (!password || !password[0]) {
        set_err(ctx, "opencode_select: no password given");
        return 0;
    }

    time_t now = ctx->time_now ? ctx->time_now() : time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    tm_now.tm_hour = 0;
    tm_now.tm_min = 0;
    tm_now.tm_sec = 0;
    time_t day_start = mktime(&tm_now);
    long long day_start_ms = (long long)day_start * 1000;

    char url[256];
    snprintf(url, sizeof(url),
             "http://%s:4096/api/session?start=%lld&order=desc&limit=%d",
             ip, day_start_ms, MAX_SESSIONS);

    char userpwd[256];
    snprintf(userpwd, sizeof(userpwd), "opencode:%s", password);

    long code = 0;
    char *body = ctx->http_get(url, userpwd, &code);
    if (!body) {
        char msg[64];
        snprintf(msg, sizeof(msg), "HTTP failed code=%ld", code);
        set_err(ctx, msg);
        return 0;
    }

    struct session sessions[MAX_SESSIONS];
    int count = 0;
    if (build_sessions_from_json(body, sessions, MAX_SESSIONS, &count) < 0) {
        free(body);
        set_err(ctx, "opencode_select: bad JSON from server");
        return 0;
    }
    free(body);

    if (count == 0) {
        set_err(ctx, "opencode_select: no sessions today");
        return 0;
    }

    char menu[MENU_MAX];
    if (build_menu_numbered(sessions, count, menu, sizeof(menu)) < 0) {
        set_err(ctx, "opencode_select: menu build failed");
        return 0;
    }
    ctx->agi_set_var("SESSION_MENU", menu);

    char cnt_str[16];
    snprintf(cnt_str, sizeof(cnt_str), "%d", count);
    ctx->agi_set_var("SESSION_COUNT", cnt_str);

    ctx->agi_verbose("opencode_select: sessions fetched", 1);

    for (int i = 0; i < count; i++) {
        if (ctx->agi_say_number) ctx->agi_say_number(i + 1);
        ctx->agi_say_digits(sessions[i].hhmm);
    }

    char digits[16] = "";
    if (ctx->agi_get_data("beep", 6000, 1, digits, sizeof(digits)) < 0 ||
        strlen(digits) != 1) {
        set_err(ctx, "opencode_select: no input or empty");
        return 0;
    }

    int idx = match_session_by_number(count, digits);
    if (idx >= 0) {
        ctx->agi_set_var("SESSION_ID", sessions[idx].id);
        ctx->agi_set_var("SESSION_ERROR", "");
        ctx->agi_verbose("opencode_select: matched", 1);
        return 0;
    }

    set_err(ctx, "opencode_select: no match");
    return 0;
}
