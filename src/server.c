#include <microhttpd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <cjson/cJSON.h>

#include "core.h"
#include "server.h"

#define MAX_BODY (10u * 1024u * 1024u)

#define TEXT_TYPE "text/plain; charset=utf-8"
#define JSON_TYPE "application/json; charset=utf-8"

struct server_ctx {
    const char *version;
    const char *token;
    char delimiter;
};

/* Тело POST-запроса, которое набирается по частям */
struct request {
    char *data;
    size_t len;
    unsigned int error; /* 0 или код HTTP-ответа об ошибке */
};

static volatile sig_atomic_t stop_requested = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static enum MHD_Result reply(struct MHD_Connection *conn, unsigned int status,
                             const char *type, const char *body,
                             enum MHD_ResponseMemoryMode mode)
{
    struct MHD_Response *resp =
        MHD_create_response_from_buffer(strlen(body), (void *)body, mode);
    if (resp == NULL) {
        return MHD_NO;
    }
    MHD_add_response_header(resp, "Content-Type", type);
    enum MHD_Result ret = MHD_queue_response(conn, status, resp);
    MHD_destroy_response(resp);
    return ret;
}

static enum MHD_Result reply_text(struct MHD_Connection *conn, unsigned int status,
                                  const char *text)
{
    return reply(conn, status, TEXT_TYPE, text, MHD_RESPMEM_PERSISTENT);
}

static enum MHD_Result reply_version(struct MHD_Connection *conn,
                                     const struct server_ctx *ctx)
{
    char host[256];
    if (gethostname(host, sizeof host) != 0) {
        strcpy(host, "unknown");
    }
    host[sizeof host - 1] = '\0';

    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return reply_text(conn, MHD_HTTP_INTERNAL_SERVER_ERROR, "не хватило памяти\n");
    }
    cJSON_AddStringToObject(obj, "app", "csv2json");
    cJSON_AddStringToObject(obj, "version", ctx->version);
    cJSON_AddStringToObject(obj, "host", host);
    const char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text == NULL) {
        return reply_text(conn, MHD_HTTP_INTERNAL_SERVER_ERROR, "не хватило памяти\n");
    }
    return reply(conn, MHD_HTTP_OK, JSON_TYPE, text, MHD_RESPMEM_MUST_FREE);
}

static int token_ok(const struct server_ctx *ctx, struct MHD_Connection *conn)
{
    if (ctx->token == NULL) {
        return 0;
    }
    const char *given = MHD_lookup_connection_value(conn, MHD_HEADER_KIND, "X-Api-Token");
    return given != NULL && strcmp(given, ctx->token) == 0;
}

/* Добавляет очередную часть тела; слишком большое тело отбрасывается */
static void append_body(struct request *req, const char *chunk, size_t size)
{
    if (req->error != 0) {
        return;
    }
    if (req->len + size > MAX_BODY) {
        req->error = 413;
        return;
    }
    char *tmp = realloc(req->data, req->len + size);
    if (tmp == NULL) {
        req->error = MHD_HTTP_INTERNAL_SERVER_ERROR;
        return;
    }
    memcpy(tmp + req->len, chunk, size);
    req->data = tmp;
    req->len += size;
}

static enum MHD_Result finish_convert(struct MHD_Connection *conn,
                                      const struct server_ctx *ctx,
                                      const struct request *req)
{
    if (req->error == 413) {
        return reply_text(conn, 413, "тело запроса слишком большое\n");
    }
    if (req->error != 0) {
        return reply_text(conn, req->error, "не хватило памяти\n");
    }

    char delimiter = ctx->delimiter;
    const char *arg = MHD_lookup_connection_value(conn, MHD_GET_ARGUMENT_KIND, "delimiter");
    if (arg != NULL && core_parse_delimiter(arg, &delimiter) != CORE_OK) {
        return reply_text(conn, MHD_HTTP_BAD_REQUEST,
                          "разделитель должен быть одним символом или \\t\n");
    }

    char *json = NULL;
    core_status st = core_convert(req->data != NULL ? req->data : "", req->len,
                                  delimiter, &json);
    if (st == CORE_OK) {
        return reply(conn, MHD_HTTP_OK, JSON_TYPE, json, MHD_RESPMEM_MUST_FREE);
    }
    free(json);
    if (st == CORE_ERR_MEMORY) {
        return reply_text(conn, MHD_HTTP_INTERNAL_SERVER_ERROR, "не хватило памяти\n");
    }
    char message[160];
    snprintf(message, sizeof message, "%s\n", core_strerror(st));
    return reply(conn, MHD_HTTP_BAD_REQUEST, TEXT_TYPE, message, MHD_RESPMEM_MUST_COPY);
}

static enum MHD_Result handle_convert(struct MHD_Connection *conn,
                                      const struct server_ctx *ctx,
                                      const char *upload_data,
                                      size_t *upload_data_size, void **con_cls)
{
    struct request *req = *con_cls;
    if (req == NULL) {
        /* Первый вызов: проверяем токен, тело еще не прочитано */
        if (!token_ok(ctx, conn)) {
            return reply_text(conn, MHD_HTTP_UNAUTHORIZED,
                              "неверный или отсутствующий токен\n");
        }
        req = calloc(1, sizeof *req);
        if (req == NULL) {
            return MHD_NO;
        }
        *con_cls = req;
        return MHD_YES;
    }
    if (*upload_data_size > 0) {
        append_body(req, upload_data, *upload_data_size);
        *upload_data_size = 0;
        return MHD_YES;
    }
    return finish_convert(conn, ctx, req);
}

static enum MHD_Result handler(void *cls, struct MHD_Connection *conn,
                               const char *url, const char *method,
                               const char *version, const char *upload_data,
                               size_t *upload_data_size, void **con_cls)
{
    const struct server_ctx *ctx = cls;
    (void)version;

    if (strcmp(url, "/api/convert") == 0) {
        if (strcmp(method, "POST") != 0) {
            return reply_text(conn, MHD_HTTP_METHOD_NOT_ALLOWED, "используйте POST\n");
        }
        return handle_convert(conn, ctx, upload_data, upload_data_size, con_cls);
    }
    if (strcmp(method, "GET") != 0) {
        return reply_text(conn, MHD_HTTP_METHOD_NOT_ALLOWED, "используйте GET\n");
    }
    if (strcmp(url, "/health") == 0 || strcmp(url, "/ready") == 0) {
        return reply_text(conn, MHD_HTTP_OK, "ok\n");
    }
    if (strcmp(url, "/version") == 0) {
        return reply_version(conn, ctx);
    }
    return reply_text(conn, MHD_HTTP_NOT_FOUND, "не найдено\n");
}

static void request_done(void *cls, struct MHD_Connection *conn, void **con_cls,
                         enum MHD_RequestTerminationCode toe)
{
    (void)cls;
    (void)conn;
    (void)toe;
    struct request *req = *con_cls;
    if (req != NULL) {
        free(req->data);
        free(req);
        *con_cls = NULL;
    }
}

int server_run(const char *version, unsigned short port, const char *token,
               char default_delimiter)
{
    struct server_ctx ctx = {version, token, default_delimiter};

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    struct MHD_Daemon *daemon = MHD_start_daemon(
        MHD_USE_INTERNAL_POLLING_THREAD, port, NULL, NULL, &handler, &ctx,
        MHD_OPTION_NOTIFY_COMPLETED, &request_done, NULL, MHD_OPTION_END);
    if (daemon == NULL) {
        fprintf(stderr, "csv2json: не удалось запустить сервер на порту %u\n", (unsigned)port);
        return 1;
    }
    printf("csv2json %s: сервер запущен на порту %u\n", version, (unsigned)port);
    fflush(stdout);

    /* Ждем сигнал остановки, проверяя флаг десять раз в секунду */
    const struct timespec pause = {0, 100000000L};
    while (!stop_requested) {
        nanosleep(&pause, NULL);
    }

    MHD_stop_daemon(daemon);
    printf("csv2json: сервер остановлен\n");
    return 0;
}
