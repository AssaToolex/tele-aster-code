/* SPDX-License-Identifier: GPL-2.0-only */
#include "test_framework.h"
#include "../asr_tiny_lib.h"
#include <string.h>

int g_pass, g_fail;

static void test_parse_int_default(void)
{
    TEST_INT("int default null", parse_int_default(NULL, 120, 1, 3600), 120);
    TEST_INT("int default empty", parse_int_default("", 120, 1, 3600), 120);
    TEST_INT("int valid", parse_int_default("30", 120, 1, 3600), 30);
    TEST_INT("int min clamp default", parse_int_default("0", 120, 1, 3600), 120);
    TEST_INT("int max clamp default", parse_int_default("99999", 120, 1, 3600), 120);
    TEST_INT("int garbage", parse_int_default("12x", 120, 1, 3600), 120);
    TEST_INT("int negative", parse_int_default("-1", 0, 0, 100), 0);
    TEST_INT("int zero allowed", parse_int_default("0", 5, 0, 100), 0);
}

static void test_url_allow_prefix(void)
{
    /* positive */
    TEST_INT("allowlist empty allows", url_has_allowed_prefix("https://example.com/h", ""), 1);
    TEST_INT("allowlist null allows", url_has_allowed_prefix("https://example.com/h", NULL), 1);
    TEST_INT("prefix match", url_has_allowed_prefix("https://127.0.0.1:8089/hook", "https://127.0.0.1"), 1);
    TEST_INT("prefix second", url_has_allowed_prefix("https://example.com/x", "https://127.0.0.1,https://example.com"), 1);
    TEST_INT("prefix spaces", url_has_allowed_prefix("https://example.com/x", " https://127.0.0.1 , https://example.com "), 1);

    /* negative */
    TEST_INT("url null", url_has_allowed_prefix(NULL, "https://a"), 0);
    TEST_INT("url empty", url_has_allowed_prefix("", "https://a"), 0);
    TEST_INT("prefix mismatch", url_has_allowed_prefix("http://evil.com/x", "https://127.0.0.1,https://example.com"), 0);
    TEST_INT("prefix partial host not enough", url_has_allowed_prefix("https://127.0.0.2/x", "https://127.0.0.1"), 0);
}

int main(void)
{
    printf("== parse_int_default ==\n");
    test_parse_int_default();
    printf("== url_has_allowed_prefix ==\n");
    test_url_allow_prefix();
    test_summary("asr_tiny_config");
    return g_fail ? 1 : 0;
}
