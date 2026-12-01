#ifndef CROSSTALK2HANDY_API_H
#define CROSSTALK2HANDY_API_H

#include <stdint.h>

#include <dangling/net/curl.h>
#include <dangling/thread/sync.h>

#define CROSSTALK2HANDY_API_BASE_URL "https://www.handyfeeling.com/api/handy/v2"
#define CROSSTALK2HANDY_API_TOK_CAP 128
#define CROSSTALK2HANDY_API_URL_CAP 1024
#define CROSSTALK2HANDY_API_HDR_CAP 192
#define CROSSTALK2HANDY_API_FIELD_MAX 16
#define CROSSTALK2HANDY_API_METHOD_GET 0
#define CROSSTALK2HANDY_API_METHOD_PUT 1

typedef uint32_t (*crosstalk2handy_api_emit_cb_t)(void *sink, const char *text);

typedef struct crosstalk2handy_api_field
{
    const char *key;
    const char *val;
} crosstalk2handy_api_field_t;

typedef struct crosstalk2handy_api
{
    ldg_net_curl_easy_ctx_t easy;
    ldg_mut_t mut;
    char tok[CROSSTALK2HANDY_API_TOK_CAP];
    uint8_t easy_ok;
    uint8_t mut_ok;
    uint8_t pudding[6];
} crosstalk2handy_api_t;

uint32_t crosstalk2handy_api_init(crosstalk2handy_api_t *api);
uint32_t crosstalk2handy_api_shutdown(crosstalk2handy_api_t *api);
uint32_t crosstalk2handy_api_tok_set(crosstalk2handy_api_t *api, const char *tok);
uint8_t crosstalk2handy_api_tok_is(crosstalk2handy_api_t *api);
uint32_t crosstalk2handy_api_call(crosstalk2handy_api_t *api, uint8_t method, const char *path, const crosstalk2handy_api_field_t *field, uint32_t field_cunt, crosstalk2handy_api_emit_cb_t emit, void *sink);

#endif
