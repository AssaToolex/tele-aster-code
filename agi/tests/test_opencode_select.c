/* SPDX-License-Identifier: GPL-2.0-only */
#include "test_framework.h"
#include "../opencode_select_lib.h"
#include <stdlib.h>
#include <string.h>

int g_pass, g_fail;

static void test_validate_ip(void)
{
    char out[16];

    /* positive */
    TEST_INT("ip valid dots", validate_and_normalize_ip("127.0.0.1", out, sizeof(out)), 0);
    TEST_STR("ip normalized dots", out, "127.0.0.1");
    TEST_INT("ip valid stars", validate_and_normalize_ip("127*000*000*002", out, sizeof(out)), 0);
    TEST_STR("ip normalized stars", out, "127.0.0.2");
    TEST_INT("ip valid mixed zeros", validate_and_normalize_ip("010*001*002*003", out, sizeof(out)), 0);
    TEST_STR("ip normalized mixed", out, "10.1.2.3");

    /* negative */
    TEST_INT("ip null input", validate_and_normalize_ip(NULL, out, sizeof(out)), -1);
    TEST_INT("ip null out", validate_and_normalize_ip("127.0.0.1", NULL, sizeof(out)), -1);
    TEST_INT("ip small out", validate_and_normalize_ip("127.0.0.1", out, 7), -1);
    TEST_INT("ip empty", validate_and_normalize_ip("", out, sizeof(out)), -1);
    TEST_INT("ip letters", validate_and_normalize_ip("127.a.0.1", out, sizeof(out)), -1);
    TEST_INT("ip too few octets", validate_and_normalize_ip("127.0.0", out, sizeof(out)), -1);
    TEST_INT("ip too many octets", validate_and_normalize_ip("1.2.3.4.5", out, sizeof(out)), -1);
    TEST_INT("ip octet >255", validate_and_normalize_ip("256.0.0.1", out, sizeof(out)), -1);
    TEST_INT("ip missing digit after sep", validate_and_normalize_ip("127..0.1", out, sizeof(out)), -1);
    TEST_INT("ip trailing sep", validate_and_normalize_ip("127.0.0.1.", out, sizeof(out)), -1);
    TEST_INT("ip leading sep", validate_and_normalize_ip(".127.0.0.1", out, sizeof(out)), -1);
    TEST_INT("ip too many digits", validate_and_normalize_ip("1270.0.0.1", out, sizeof(out)), -1);
    TEST_INT("ip negative-like", validate_and_normalize_ip("-1.0.0.1", out, sizeof(out)), -1);
}

static void test_match_session_by_number(void)
{
    /* positive */
    TEST_INT("match 1 of 3", match_session_by_number(3, "1"), 0);
    TEST_INT("match 3 of 3", match_session_by_number(3, "3"), 2);

    /* negative */
    TEST_INT("match null", match_session_by_number(3, NULL), -1);
    TEST_INT("match empty", match_session_by_number(3, ""), -1);
    TEST_INT("match too long", match_session_by_number(3, "12"), -1);
    TEST_INT("match zero", match_session_by_number(3, "0"), -1);
    TEST_INT("match letter", match_session_by_number(3, "a"), -1);
    TEST_INT("match out of range", match_session_by_number(3, "4"), -1);
    TEST_INT("match count zero", match_session_by_number(0, "1"), -1);
    TEST_INT("match negative char", match_session_by_number(3, "-"), -1);
}

static void test_parse_get_data_result(void)
{
    char out[32];

    /* positive */
    TEST_INT("getdata ok 1", parse_get_data_result("200 result=1", out, sizeof(out)), 0);
    TEST_STR("getdata value 1", out, "1");
    TEST_INT("getdata ok 12", parse_get_data_result("200 result=12 (timeout)", out, sizeof(out)), 0);
    TEST_STR("getdata value 12", out, "12");

    /* negative */
    TEST_INT("getdata null line", parse_get_data_result(NULL, out, sizeof(out)), -1);
    TEST_INT("getdata null out", parse_get_data_result("200 result=1", NULL, sizeof(out)), -1);
    TEST_INT("getdata no result", parse_get_data_result("200 something", out, sizeof(out)), -1);
    TEST_INT("getdata -1", parse_get_data_result("200 result=-1", out, sizeof(out)), -1);
    TEST_INT("getdata empty result", parse_get_data_result("200 result=", out, sizeof(out)), 0);
    TEST_STR("getdata empty value", out, "");
}

static void test_build_menu_and_sessions(void)
{
    struct session sessions[MAX_SESSIONS];
    int count = 0;
    char menu[MENU_MAX];

    /* positive JSON */
    const char *json = "[{\"id\":\"ses_1\",\"time\":{\"updated\":4102444800000}},"
                       "{\"id\":\"ses_2\",\"updated_at\":4102444800}]";
    TEST_INT("sessions parse ok", build_sessions_from_json(json, sessions, MAX_SESSIONS, &count), 0);
    TEST_INT("sessions count", count, 2);
    TEST_STR("session id1", sessions[0].id, "ses_1");
    TEST_STR("session id2", sessions[1].id, "ses_2");
    TEST_INT("menu ok", build_menu_numbered(sessions, count, menu, sizeof(menu)), 0);
    TEST_STR("menu content", menu, "1=ses_1;2=ses_2");

    /* wrapper object */
    const char *wrapped = "{\"data\":[{\"session_id\":\"abc\",\"created\":1700000000000}]}";
    TEST_INT("wrapped parse ok", build_sessions_from_json(wrapped, sessions, MAX_SESSIONS, &count), 0);
    TEST_INT("wrapped count", count, 1);
    TEST_STR("wrapped id", sessions[0].id, "abc");

    /* negative JSON */
    TEST_INT("sessions null body", build_sessions_from_json(NULL, sessions, MAX_SESSIONS, &count), -1);
    TEST_INT("sessions bad json", build_sessions_from_json("{bad", sessions, MAX_SESSIONS, &count), -1);
    TEST_INT("sessions not array", build_sessions_from_json("{\"x\":1}", sessions, MAX_SESSIONS, &count), -1);
    {
        struct session s2[2];
        memset(s2, 0, sizeof(s2));
        strcpy(s2[0].id, "abc");
        strcpy(s2[1].id, "def");
        TEST_INT("menu null", build_menu_numbered(s2, 2, NULL, sizeof(menu)), -1);
        TEST_INT("menu small", build_menu_numbered(s2, 2, menu, 4), -1);
    }

    /* extract ts */
    TEST_INT("ts null", extract_ts_ms_from_json(NULL), -1);
    TEST_INT("ts bad json", extract_ts_ms_from_json("{"), -1);
    TEST("ts iso positive", extract_ts_ms_from_json("{\"updated_at\":\"2026-01-02T10:20:30Z\"}") > 0);
    TEST("ts epoch seconds", extract_ts_ms_from_json("{\"updated\":1700000000}") == 1700000000000LL);
}

static char *mock_http_body;
static long mock_http_code;
static int mock_get_data_calls;
static const char *mock_get_data_resp;
static char last_session_id[128];
static char last_error[128];
static int verbose_count;

static char *mock_http_get(const char *url, const char *userpwd, long *out_code)
{
    (void)url; (void)userpwd;
    if (out_code) *out_code = mock_http_code;
    return mock_http_body ? strdup(mock_http_body) : NULL;
}
static int mock_agi_send(const char *cmd) { (void)cmd; return 0; }
static int mock_agi_read(char *buf, size_t size) { if (size) buf[0] = '\0'; return 0; }
static void mock_set_var(const char *name, const char *value)
{
    if (strcmp(name, "SESSION_ID") == 0) strncpy(last_session_id, value, sizeof(last_session_id)-1);
    if (strcmp(name, "SESSION_ERROR") == 0) strncpy(last_error, value, sizeof(last_error)-1);
}
static int mock_get_data(const char *file, int timeout_ms, int maxdigits, char *out, size_t outsize)
{
    (void)file; (void)timeout_ms; (void)maxdigits;
    mock_get_data_calls++;
    if (!mock_get_data_resp) return -1;
    strncpy(out, mock_get_data_resp, outsize - 1);
    out[outsize - 1] = '\0';
    return 0;
}
static void mock_verbose(const char *msg, int level) { (void)msg; (void)level; verbose_count++; }
static void mock_say_digits(const char *digits) { (void)digits; }
static void mock_say_number(int number) { (void)number; }

static void reset_mock(void)
{
    mock_http_body = NULL;
    mock_http_code = 0;
    mock_get_data_calls = 0;
    mock_get_data_resp = "1";
    last_session_id[0] = '\0';
    last_error[0] = '\0';
    verbose_count = 0;
}

static void test_opencode_select_run(void)
{
    struct opencode_ctx ctx = {
        .http_get = mock_http_get,
        .agi_send = mock_agi_send,
        .agi_read = mock_agi_read,
        .agi_set_var = mock_set_var,
        .agi_get_data = mock_get_data,
        .agi_verbose = mock_verbose,
        .agi_say_digits = mock_say_digits,
        .agi_say_number = mock_say_number,
        .time_now = NULL,
    };

    /* positive */
    reset_mock();
    mock_http_code = 200;
    mock_http_body = "[{\"id\":\"ses_ok\",\"time\":{\"updated\":4102444800000}}]";
    mock_get_data_resp = "1";
    TEST_INT("run ok", opencode_select_run(&ctx, "127.0.0.1", "pw"), 0);
    TEST_STR("run selected id", last_session_id, "ses_ok");
    TEST_STR("run no error", last_error, "");

    /* negative: missing ip */
    reset_mock();
    TEST_INT("run missing ip", opencode_select_run(&ctx, "", "pw"), 0);
    TEST_STR("run missing ip err", last_error, "opencode_select: no IP given");
    TEST_STR("run missing ip id empty", last_session_id, "");

    /* negative: missing password */
    reset_mock();
    TEST_INT("run missing pw", opencode_select_run(&ctx, "127.0.0.1", ""), 0);
    TEST_STR("run missing pw err", last_error, "opencode_select: no password given");

    /* negative: http fail */
    reset_mock();
    mock_http_code = 500;
    mock_http_body = NULL;
    TEST_INT("run http fail", opencode_select_run(&ctx, "127.0.0.1", "pw"), 0);
    TEST("run http fail err", strstr(last_error, "HTTP failed") != NULL);

    /* negative: bad json */
    reset_mock();
    mock_http_code = 200;
    mock_http_body = "{bad";
    TEST_INT("run bad json", opencode_select_run(&ctx, "127.0.0.1", "pw"), 0);
    TEST_STR("run bad json err", last_error, "opencode_select: bad JSON from server");

    /* negative: no sessions */
    reset_mock();
    mock_http_code = 200;
    mock_http_body = "[]";
    TEST_INT("run no sessions", opencode_select_run(&ctx, "127.0.0.1", "pw"), 0);
    TEST_STR("run no sessions err", last_error, "opencode_select: no sessions today");

    /* negative: invalid selection */
    reset_mock();
    mock_http_code = 200;
    mock_http_body = "[{\"id\":\"ses_ok\",\"time\":{\"updated\":4102444800000}}]";
    mock_get_data_resp = "9";
    TEST_INT("run bad selection rc", opencode_select_run(&ctx, "127.0.0.1", "pw"), 0);
    TEST_STR("run bad selection err", last_error, "opencode_select: no match");
    TEST_STR("run bad selection id empty", last_session_id, "");

    /* negative: null ctx */
    reset_mock();
    TEST_INT("run null ctx", opencode_select_run(NULL, "127.0.0.1", "pw"), -1);
}

int main(void)
{
    printf("== validate_and_normalize_ip ==\n");
    test_validate_ip();
    printf("== match_session_by_number ==\n");
    test_match_session_by_number();
    printf("== parse_get_data_result ==\n");
    test_parse_get_data_result();
    printf("== build_menu/sessions/json ==\n");
    test_build_menu_and_sessions();
    printf("== opencode_select_run ==\n");
    test_opencode_select_run();
    test_summary("opencode_select_lib");
    return g_fail ? 1 : 0;
}
