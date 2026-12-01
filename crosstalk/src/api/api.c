#include <stdint.h>
#include <stdlib.h>

#include <cjson/cJSON.h>

#include <dangling/core/err.h>
#include <dangling/core/macros.h>
#include <dangling/mem/cpy.h>
#include <dangling/mem/secure.h>
#include <dangling/net/curl.h>
#include <dangling/parse/parse.h>
#include <dangling/str/fmt.h>
#include <dangling/str/str.h>
#include <dangling/thread/sync.h>

#include "api/api.h"

#define API_BODY_EMPTY "{}"
#define API_BODY_CAP 8192
#define API_WORD_TRUE "true"
#define API_WORD_FALSE "false"
#define API_QUERY_LEAD "?"
#define API_QUERY_SEP "&"
#define API_QUERY_ASSIGN "="
#define API_URL_FMT "%.127s%.255s"
#define API_HDR_TOK_FMT "X-Connection-Key: %.127s"
#define API_HDR_TYPE "Content-Type: application/json"
#define API_HDR_ACCEPT "Accept: application/json"
#define API_STATUS_FMT "http: %u32"
#define API_RAW_CAP 2048
#define API_SAFE_DIGIT_MIN '0'
#define API_SAFE_DIGIT_MAX '9'
#define API_SAFE_LOWER_MIN 'a'
#define API_SAFE_LOWER_MAX 'z'
#define API_SAFE_UPPER_MIN 'A'
#define API_SAFE_UPPER_MAX 'Z'
#define API_SAFE_DASH '-'
#define API_SAFE_UNDER '_'
#define API_SAFE_DOT '.'

static uint8_t api_safe_ch_is(char ch)
{
    if (ch >= API_SAFE_DIGIT_MIN && ch <= API_SAFE_DIGIT_MAX) { return LDG_TRUTH_TRUE; }

    if (ch >= API_SAFE_LOWER_MIN && ch <= API_SAFE_LOWER_MAX) { return LDG_TRUTH_TRUE; }

    if (ch >= API_SAFE_UPPER_MIN && ch <= API_SAFE_UPPER_MAX) { return LDG_TRUTH_TRUE; }

    if (ch == API_SAFE_DASH || ch == API_SAFE_UNDER || ch == API_SAFE_DOT) { return LDG_TRUTH_TRUE; }

    return LDG_TRUTH_FALSE;
}

static uint8_t api_safe_is(const char *text)
{
    uint64_t at = 0;

    if (text[0] == LDG_STR_TERM) { return LDG_TRUTH_FALSE; }

    for (at = 0; text[at] != LDG_STR_TERM; at++) { if (api_safe_ch_is(text[at]) != LDG_TRUTH_TRUE) { return LDG_TRUTH_FALSE; } }

    return LDG_TRUTH_TRUE;
}

static uint32_t api_query_build(const crosstalk2handy_api_field_t *field, uint32_t field_cunt, char *url, uint64_t cap)
{
    uint32_t idx = 0;
    uint32_t res = LDG_ERR_AOK;

    for (idx = 0; idx < field_cunt; idx++)
    {
        if (LDG_UNLIKELY(api_safe_is(field[idx].key) != LDG_TRUTH_TRUE || api_safe_is(field[idx].val) != LDG_TRUTH_TRUE)) { return LDG_ERR_FUNC_ARG_INVALID; }

        res = ldg_str_concatenate(url, idx == 0 ? API_QUERY_LEAD : API_QUERY_SEP, cap);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_concatenate(url, field[idx].key, cap); }

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_concatenate(url, API_QUERY_ASSIGN, cap); }

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_concatenate(url, field[idx].val, cap); }

        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }
    }

    return LDG_ERR_AOK;
}

static uint32_t api_val_add(cJSON *obj, const char *key, const char *val)
{
    cJSON *item = 0x0;
    char *end = 0x0;
    double num = 0;

    if (ldg_parse_streq_is(val, API_WORD_TRUE) == LDG_TRUTH_TRUE) { item = cJSON_AddTrueToObject(obj, key); }
    else if (ldg_parse_streq_is(val, API_WORD_FALSE) == LDG_TRUTH_TRUE) { item = cJSON_AddFalseToObject(obj, key); }
    else
    {
        num = strtod(val, &end);

        if (end != 0x0 && end != val && *end == LDG_STR_TERM) { item = cJSON_AddNumberToObject(obj, key, num); }
        else { item = cJSON_AddStringToObject(obj, key, val); }
    }

    if (LDG_UNLIKELY(item == 0x0)) { return LDG_ERR_ALLOC_NULL; }

    return LDG_ERR_AOK;
}

static uint32_t api_body_build(const crosstalk2handy_api_field_t *field, uint32_t field_cunt, char **out)
{
    cJSON *obj = 0x0;
    char *text = 0x0;
    uint32_t idx = 0;
    uint32_t res = LDG_ERR_AOK;

    *out = 0x0;

    obj = cJSON_CreateObject();
    if (LDG_UNLIKELY(obj == 0x0)) { return LDG_ERR_ALLOC_NULL; }

    for (idx = 0; idx < field_cunt && res == LDG_ERR_AOK; idx++) { res = api_val_add(obj, field[idx].key, field[idx].val); }

    if (LDG_LIKELY(res == LDG_ERR_AOK))
    {
        text = cJSON_PrintUnformatted(obj);
        if (LDG_UNLIKELY(text == 0x0)) { res = LDG_ERR_ALLOC_NULL; }
    }

    cJSON_Delete(obj);

    *out = text;

    return res;
}

static uint32_t api_hdrs_build(const char *tok, void **out)
{
    char line[CROSSTALK2HANDY_API_HDR_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    *out = 0x0;

    ret = ldg_str_fmt(line, (uint64_t)sizeof(line), &len, API_HDR_TOK_FMT, tok);
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = ldg_net_curl_hdr_append(out, line); }

    res = ldg_mem_secure_zero(line, (uint64_t)sizeof(line));
    if (LDG_LIKELY(res == LDG_ERR_AOK) && LDG_UNLIKELY(ret != LDG_ERR_AOK))
    {
        ldg_net_curl_hdr_destroy(out);
        return ret;
    }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_net_curl_hdr_append(out, API_HDR_TYPE); }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_net_curl_hdr_append(out, API_HDR_ACCEPT); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { ldg_net_curl_hdr_destroy(out); }

    return res;
}

static uint32_t api_resp_emit(const ldg_net_curl_resp_t *resp, crosstalk2handy_api_emit_cb_t emit, void *sink)
{
    char line[API_RAW_CAP] = LDG_ARR_ZERO_INIT;
    cJSON *doc = 0x0;
    char *text = 0x0;
    uint64_t len = 0;
    uint64_t cpy_len = 0;
    uint32_t res = 0;

    res = ldg_str_fmt(line, (uint64_t)sizeof(line), &len, API_STATUS_FMT, resp->status);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = emit(sink, line); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (resp->data == 0x0 || resp->size == 0) { return LDG_ERR_AOK; }

    doc = cJSON_ParseWithLength(resp->data, resp->size);
    if (doc != 0x0)
    {
        text = cJSON_PrintUnformatted(doc);
        cJSON_Delete(doc);

        if (LDG_UNLIKELY(text == 0x0)) { return LDG_ERR_ALLOC_NULL; }

        res = emit(sink, text);
        cJSON_free(text);

        return res;
    }

    cpy_len = resp->size < (uint64_t)sizeof(line) - (uint64_t)LDG_STR_TERM_SIZE ? resp->size : (uint64_t)sizeof(line) - (uint64_t)LDG_STR_TERM_SIZE;

    res = ldg_mem_cpy(line, resp->data, cpy_len);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    line[cpy_len] = LDG_STR_TERM;

    return emit(sink, line);
}

static uint32_t api_call_run(crosstalk2handy_api_t *api, uint8_t method, const char *path, const crosstalk2handy_api_field_t *field, uint32_t field_cunt, crosstalk2handy_api_emit_cb_t emit, void *sink)
{
    ldg_net_curl_resp_t resp = LDG_STRUCT_ZERO_INIT;
    char url[CROSSTALK2HANDY_API_URL_CAP] = LDG_ARR_ZERO_INIT;
    void *hdrs = 0x0;
    char *body = 0x0;
    const char *payload = API_BODY_EMPTY;
    uint64_t payload_len = 0;
    uint64_t len = 0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(api->tok[0] == LDG_STR_TERM)) { return LDG_ERR_NOT_INIT; }

    res = ldg_str_fmt(url, (uint64_t)sizeof(url), &len, API_URL_FMT, CROSSTALK2HANDY_API_BASE_URL, path);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (method == (uint8_t)CROSSTALK2HANDY_API_METHOD_GET && field_cunt != 0)
    {
        res = api_query_build(field, field_cunt, url, (uint64_t)sizeof(url));
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }
    }

    if (method == (uint8_t)CROSSTALK2HANDY_API_METHOD_PUT && field_cunt != 0)
    {
        res = api_body_build(field, field_cunt, &body);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK))
        {
            if (body != 0x0) { cJSON_free(body); }

            return res;
        }

        payload = body;
    }

    res = ldg_str_len_get(payload, (uint64_t)API_BODY_CAP, &payload_len);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = api_hdrs_build(api->tok, &hdrs); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        if (body != 0x0) { cJSON_free(body); }

        return res;
    }

    ldg_net_curl_resp_init(&resp);

    if (method == (uint8_t)CROSSTALK2HANDY_API_METHOD_PUT) { res = ldg_net_curl_easy_put(&api->easy, url, payload, payload_len, hdrs, &resp); }
    else { res = ldg_net_curl_easy_get(&api->easy, url, hdrs, &resp); }

    ldg_net_curl_hdr_destroy(&hdrs);

    if (body != 0x0) { cJSON_free(body); }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = api_resp_emit(&resp, emit, sink); }

    ldg_net_curl_resp_free(&resp);

    return res;
}

uint32_t crosstalk2handy_api_init(crosstalk2handy_api_t *api)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(api == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = ldg_mem_zero(api, (uint64_t)sizeof(crosstalk2handy_api_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mut_init(&api->mut, LDG_TRUTH_FALSE);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    api->mut_ok = LDG_TRUTH_TRUE;

    res = ldg_net_curl_easy_ctx_create(&api->easy);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    api->easy_ok = LDG_TRUTH_TRUE;

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_api_shutdown(crosstalk2handy_api_t *api)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(api == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (api->easy_ok == LDG_TRUTH_TRUE) { ldg_net_curl_easy_ctx_destroy(&api->easy); }

    api->easy_ok = LDG_TRUTH_FALSE;

    res = ldg_mem_secure_zero(api->tok, (uint64_t)sizeof(api->tok));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (api->mut_ok != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    api->mut_ok = LDG_TRUTH_FALSE;

    return ldg_mut_destroy(&api->mut);
}

uint32_t crosstalk2handy_api_tok_set(crosstalk2handy_api_t *api, const char *tok)
{
    uint64_t len = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(api == 0x0 || tok == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(api->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_str_len_get(tok, (uint64_t)CROSSTALK2HANDY_API_TOK_CAP, &len);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(len == 0)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(len >= (uint64_t)CROSSTALK2HANDY_API_TOK_CAP)) { return LDG_ERR_STR_TRUNC; }

    if (LDG_UNLIKELY(api_safe_is(tok) != LDG_TRUTH_TRUE)) { return LDG_ERR_FUNC_ARG_INVALID; }

    res = ldg_mut_lock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = ldg_mem_secure_zero(api->tok, (uint64_t)sizeof(api->tok));
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = ldg_str_rbrcpy(api->tok, tok, (uint64_t)sizeof(api->tok)); }

    res = ldg_mut_unlock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

uint8_t crosstalk2handy_api_tok_is(crosstalk2handy_api_t *api)
{
    uint32_t res = 0;
    uint8_t set = LDG_TRUTH_FALSE;

    if (LDG_UNLIKELY(api == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(api->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return (uint8_t)res; }

    if (api->tok[0] != LDG_STR_TERM) { set = LDG_TRUTH_TRUE; }

    res = ldg_mut_unlock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return (uint8_t)res; }

    return set;
}

uint32_t crosstalk2handy_api_call(crosstalk2handy_api_t *api, uint8_t method, const char *path, const crosstalk2handy_api_field_t *field, uint32_t field_cunt, crosstalk2handy_api_emit_cb_t emit, void *sink)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(api == 0x0 || path == 0x0 || emit == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(field_cunt != 0 && field == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(method != (uint8_t)CROSSTALK2HANDY_API_METHOD_GET && method != (uint8_t)CROSSTALK2HANDY_API_METHOD_PUT)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(api->easy_ok != LDG_TRUTH_TRUE || api->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = api_call_run(api, method, path, field, field_cunt, emit, sink);

    res = ldg_mut_unlock(&api->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}
