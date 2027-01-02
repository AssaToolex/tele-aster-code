/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ASR_WEBHOOK_H
#define ASR_WEBHOOK_H

#include <stddef.h>

struct webhook_job {
    char *url;
    char *payload;
    char *bearer;
    int   timeout_ms;
    int   insecure_tls; /* 0=verify (default), 1=skip verification */
};

int  webhook_fire_async(struct webhook_job *job);
void webhook_free(struct webhook_job *job);
int  webhook_active_count(void);
void webhook_shutdown(void);

#endif
