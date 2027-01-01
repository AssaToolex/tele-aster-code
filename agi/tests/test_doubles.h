/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TEST_DOUBLES_H
#define TEST_DOUBLES_H

#include "../asr_tiny_lib.h"

void mock_ops_reset(void);
void mock_ops_enqueue_push(const char *event_json);
void mock_ops_set_finish(const char *event_json);
void mock_ops_fail_on_session_new(void);
void mock_ops_fail_on_push(void);
void mock_ops_fail_on_finish(void);

int mock_ops_session_new_calls(void);
int mock_ops_session_free_calls(void);
int mock_ops_push_calls(void);
int mock_ops_finish_calls(void);
const char *mock_ops_last_lang(void);
const char *mock_ops_last_start_lang(void);

extern const struct tinyasr_ops mock_tinyasr_ops;

#endif
