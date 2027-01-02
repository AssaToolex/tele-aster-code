/* SPDX-License-Identifier: GPL-2.0-only */
#include "asterisk.h"
#include "asterisk/logger.h"
#include "asterisk/lock.h"
#include "asterisk/utils.h"

#include <curl/curl.h>
#include <pthread.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "webhook.h"

#define WEBHOOK_MAX_ATTEMPTS 2
#define WEBHOOK_RETRY_MS     1000

static ast_mutex_t active_lock = AST_MUTEX_INIT_VALUE;
static int active_count = 0;
static volatile int g_cancel = 0;

void webhook_shutdown(void) { g_cancel = 1; }

int webhook_active_count(void)
{
    int n;
    ast_mutex_lock(&active_lock);
    n = active_count;
    ast_mutex_unlock(&active_lock);
    return n;
}

static size_t discard_cb(void *ptr, size_t size, size_t nmemb, void *ud)
{
    (void)ptr; (void)ud;
    return size * nmemb;
}

static int do_http_attempt(const struct webhook_job *job,
                           char *errbuf, size_t errbuf_size)
{
    CURL *curl = curl_easy_init();
    struct curl_slist *headers = NULL;
    char auth_hdr[512];
    CURLcode rc;
    long code = 0;
    int result = -1;

    if (!curl) {
        snprintf(errbuf, errbuf_size, "curl_easy_init failed");
        return -1;
    }

    curl_easy_setopt(curl, CURLOPT_URL, job->url);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, job->payload);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)strlen(job->payload));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard_cb);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)job->timeout_ms);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    if (job->insecure_tls) {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    }
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "asterisk-asrtiny/1.0");

    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Expect:");
    if (job->bearer && job->bearer[0]) {
        if (strncasecmp(job->bearer, "Bearer ", 7) == 0 ||
            strncasecmp(job->bearer, "Basic ", 6) == 0) {
            snprintf(auth_hdr, sizeof(auth_hdr),
                     "Authorization: %s", job->bearer);
        } else {
            snprintf(auth_hdr, sizeof(auth_hdr),
                     "Authorization: Bearer %s", job->bearer);
        }
        headers = curl_slist_append(headers, auth_hdr);
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        snprintf(errbuf, errbuf_size, "%s", curl_easy_strerror(rc));
    } else {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        if (code >= 200 && code < 300) {
            result = 0;
        } else {
            snprintf(errbuf, errbuf_size, "HTTP %ld", code);
        }
    }

    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return result;
}

static void *worker(void *arg)
{
    struct webhook_job *job = arg;
    char errbuf[128] = "";

    for (int attempt = 1; attempt <= WEBHOOK_MAX_ATTEMPTS; attempt++) {
        if (g_cancel) {
            ast_log(LOG_DEBUG, "webhook: cancelled\n");
            break;
        }
        errbuf[0] = '\0';
        if (do_http_attempt(job, errbuf, sizeof(errbuf)) == 0) {
            ast_log(LOG_DEBUG, "webhook: %s -> OK (attempt %d)\n",
                    job->url, attempt);
            break;
        }
        if (attempt < WEBHOOK_MAX_ATTEMPTS) {
            usleep(WEBHOOK_RETRY_MS * 1000);
        } else {
            ast_log(LOG_WARNING, "webhook: %s -> %s (gave up)\n",
                    job->url, errbuf);
        }
    }

    ast_mutex_lock(&active_lock);
    active_count--;
    ast_mutex_unlock(&active_lock);
    webhook_free(job);
    return NULL;
}

int webhook_fire_async(struct webhook_job *job)
{
    pthread_t tid;
    pthread_attr_t attr;
    int rc;

    ast_mutex_lock(&active_lock);
    active_count++;
    ast_mutex_unlock(&active_lock);

    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    rc = pthread_create(&tid, &attr, worker, job);
    pthread_attr_destroy(&attr);

    if (rc != 0) {
        ast_log(LOG_WARNING, "webhook: pthread_create failed\n");
        ast_mutex_lock(&active_lock);
        active_count--;
        ast_mutex_unlock(&active_lock);
        webhook_free(job);
        return -1;
    }
    return 0;
}

void webhook_free(struct webhook_job *job)
{
    if (!job) return;
    ast_free(job->url);
    ast_free(job->payload);
    ast_free(job->bearer);
    ast_free(job);
}
