#include <stdint.h>

#include <dangling/core/err.h>
#include <dangling/core/macros.h>
#include <dangling/mem/alloc.h>
#include <dangling/mem/cpy.h>
#include <dangling/parse/parse.h>
#include <dangling/str/fmt.h>
#include <dangling/str/str.h>

#include <libresteam/mod/mod.h>

#include "api/api.h"
#include "haptic/haptic.h"
#include "hdy/hdy.h"
#include "pad/pad.h"

#define HDY_STEP 1
#define HDY_ARGUMENT_WORD 0
#define HDY_ARGUMENT_HD 1
#define HDY_ARGUMENT_CUNT_BARE 1
#define HDY_ARGUMENT_CUNT_HD 2
#define HDY_OP_NONE ""
#define HDY_ASSIGN '='
#define HDY_ARGUMENT_CAP 256
#define HDY_TEXT_CAP 192

#define HDY_WORD_HELP "help"
#define HDY_WORD_TOK "tok"
#define HDY_WORD_PAD "pad"
#define HDY_WORD_ON "on"
#define HDY_WORD_OFF "off"
#define HDY_WORD_STROKE "stroke"
#define HDY_WORD_STICK "stick"
#define HDY_WORD_CAP "cap"
#define HDY_ARGUMENT_TAIL 2
#define HDY_ARGUMENT_CUNT_TAIL 3
#define HDY_PAD_CAP_FMT "pad: cap: %u32"
#define HDY_WORD_VIBRATE "vibrate"
#define HDY_ARGUMENT_PAIR 3
#define HDY_ARGUMENT_CUNT_PAIR 4
#define HDY_VIBRATE_MAX 255
#define HDY_VIBRATE_OFF 0
#define HDY_PAD_VIBRATE_FMT "pad: vibrate; lhs: %u32; rhs: %u32"
#define HDY_WORD_HAPTIC "haptic"
#define HDY_ARGUMENT_CUNT_HAPTIC_BOTH 4
#define HDY_ARGUMENT_CUNT_HAPTIC_EACH 5
#define HDY_ARGUMENT_HAPTIC_FREQ 2
#define HDY_ARGUMENT_HAPTIC_LHS 3
#define HDY_ARGUMENT_HAPTIC_RHS 4
#define HDY_HAPTIC_OFF 0
#define HDY_HAPTIC_MAX 255
#define HDY_PAD_HAPTIC_FMT "pad: haptic; freq: %u32; lhs: %u32; rhs: %u32"
#define HDY_WORD_FILE "file"
#define HDY_ARGUMENT_CLIP_PATH 3
#define HDY_ARGUMENT_CLIP_LHS 4
#define HDY_ARGUMENT_CLIP_RHS 5
#define HDY_ARGUMENT_CUNT_CLIP_PATH 4
#define HDY_ARGUMENT_CUNT_CLIP_BOTH 5
#define HDY_ARGUMENT_CUNT_CLIP_EACH 6
#define HDY_PAD_CLIP_FMT "pad: haptic file; lhs: %u32; rhs: %u32"
#define HDY_LOG_HAPTIC_INIT_FMT "hdy: haptic init failed; err: %u32"
#define HDY_LOG_TICK_FMT "hdy: tick; err: %u32"
#define HDY_LOG_DEVREG_INIT_FMT "hdy: devreg init; err: %u32"
#define HDY_LOG_DEVREG_FOUND_FMT "hdy: devreg found; addr: 0x%X64"

#define HDY_HELP_TOK_TEXT "hdy tok <tok>: set the connection key; hdy tok: say whether one is set"
#define HDY_HELP_PAD_TEXT "hdy pad on: DualSense tilt sets the position; hdy pad stick: left stick sets the position; hdy pad stroke: hand rhythm drives HAMP; hdy pad cap <n>: velocity cap in percent, zero for none; hdy pad vibrate [<lhs> [<rhs>]]: DualSense motors, none for off; hdy pad off: stop; hdy pad: state"
#define HDY_PAD_ON_TEXT "pad: on"
#define HDY_PAD_STROKE_TEXT "pad: stroke"
#define HDY_PAD_STICK_TEXT "pad: stick"
#define HDY_PAD_OFF_TEXT "pad: off"
#define HDY_PAD_STATE_FMT "pad: running: %u32; reports: %u64; sends: %u64; pos: %u32; last err: %u32"
#define HDY_HELP_ARGUMENT_TEXT "key=value arguments become the JSON body of a PUT or the query of a GET; true, false and numbers keep their type"
#define HDY_HELP_ENDPOINT_FMT "hdy %.15s %.15s: %.7s %.63s"
#define HDY_TOK_SET_TEXT "tok: set"
#define HDY_TOK_UNSET_TEXT "tok: unset"
#define HDY_METHOD_GET_TEXT "GET"
#define HDY_METHOD_PUT_TEXT "PUT"
#define HDY_METHOD_BOTH_TEXT "GET/PUT"

#define HDY_LOG_READY_FMT "hdy: ready; base: %.127s"
#define HDY_LOG_ALLOC_FMT "hdy: context alloc failed; err: %u32"
#define HDY_LOG_API_INIT_FMT "hdy: api init failed; err: %u32"
#define HDY_LOG_PAD_INIT_FMT "hdy: pad init failed; err: %u32"
#define HDY_LOG_STOP_FMT "hdy: stopped; err: %u32"

typedef struct hdy_endpoint
{
    const char *group;
    const char *op;
    const char *path;
    uint8_t get_ok;
    uint8_t put_ok;
    uint8_t pudding[6];
} hdy_endpoint_t;

static uint32_t hdy_endpoint_get(uint32_t idx, const hdy_endpoint_t **out)
{
    static const hdy_endpoint_t endpoint[] = {
        { "mode", HDY_OP_NONE, "/mode", LDG_TRUTH_TRUE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "connected", HDY_OP_NONE, "/connected", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "info", HDY_OP_NONE, "/info", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "settings", HDY_OP_NONE, "/settings", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "status", HDY_OP_NONE, "/status", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "hamp", "start", "/hamp/start", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hamp", "stop", "/hamp/stop", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hamp", "velocity", "/hamp/velocity", LDG_TRUTH_TRUE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hamp", "state", "/hamp/state", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "hdsp", "xava", "/hdsp/xava", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hdsp", "xpva", "/hdsp/xpva", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hdsp", "xpvp", "/hdsp/xpvp", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hdsp", "xat", "/hdsp/xat", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hdsp", "xpt", "/hdsp/xpt", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hssp", "play", "/hssp/play", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hssp", "stop", "/hssp/stop", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hssp", "setup", "/hssp/setup", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hssp", "loop", "/hssp/loop", LDG_TRUTH_TRUE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hssp", "state", "/hssp/state", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "hstp", "time", "/hstp/time", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "hstp", "offset", "/hstp/offset", LDG_TRUTH_TRUE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "hstp", "rtd", "/hstp/rtd", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "hstp", "sync", "/hstp/sync", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "maintenance", "restart", "/maintenance/restart", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "maintenance", "update", "/maintenance/update/perform", LDG_TRUTH_FALSE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "maintenance", "update-status", "/maintenance/update/status", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "ota", "latest", "/ota/latest", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "slide", HDY_OP_NONE, "/slide", LDG_TRUTH_TRUE, LDG_TRUTH_TRUE, LDG_ARR_ZERO_INIT },
        { "slide", "position", "/slide/position/absolute", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT },
        { "servertime", HDY_OP_NONE, "/servertime", LDG_TRUTH_TRUE, LDG_TRUTH_FALSE, LDG_ARR_ZERO_INIT }
    };

    *out = 0x0;

    if (idx >= (uint32_t)(sizeof(endpoint) / sizeof(endpoint[0]))) { return LDG_ERR_NOT_FOUND; }

    *out = &endpoint[idx];

    return LDG_ERR_AOK;
}

static uint32_t hdy_endpoint_find(uint32_t argument_cunt, char **argument, const hdy_endpoint_t **out, uint32_t *out_field_at)
{
    const hdy_endpoint_t *endpoint = 0x0;
    const char *op = HDY_OP_NONE;
    uint64_t sep = 0;
    uint32_t field_at = (uint32_t)HDY_ARGUMENT_HD;
    uint32_t idx = 0;

    *out = 0x0;
    *out_field_at = 0;

    if (argument_cunt > (uint32_t)HDY_ARGUMENT_HD && ldg_str_char_find(argument[HDY_ARGUMENT_HD], HDY_ASSIGN, (uint64_t)HDY_ARGUMENT_CAP, &sep) != LDG_ERR_AOK)
    {
        op = argument[HDY_ARGUMENT_HD];
        field_at = (uint32_t)HDY_ARGUMENT_HD + (uint32_t)HDY_STEP;
    }

    for (idx = 0; hdy_endpoint_get(idx, &endpoint) == LDG_ERR_AOK; idx++)
    {
        if (ldg_parse_streq_is(endpoint->group, argument[HDY_ARGUMENT_WORD]) != LDG_TRUTH_TRUE || ldg_parse_streq_is(endpoint->op, op) != LDG_TRUTH_TRUE) { continue; }

        *out = endpoint;
        *out_field_at = field_at;

        return LDG_ERR_AOK;
    }

    return LDG_ERR_NOT_FOUND;
}

static uint32_t hdy_fields_take(uint32_t argument_cunt, char **argument, uint32_t field_at, crosstalk2handy_api_field_t *field, uint32_t cap, uint32_t *out_cunt)
{
    uint64_t sep = 0;
    uint32_t cunt = 0;
    uint32_t at = 0;
    uint32_t res = 0;

    *out_cunt = 0;

    for (at = field_at; at < argument_cunt; at++)
    {
        if (LDG_UNLIKELY(cunt == cap)) { return LDG_ERR_FULL; }

        res = ldg_str_char_find(argument[at], HDY_ASSIGN, (uint64_t)HDY_ARGUMENT_CAP, &sep);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK || sep == 0)) { return LDG_ERR_FUNC_ARG_INVALID; }

        argument[at][sep] = LDG_STR_TERM;
        field[cunt].key = argument[at];
        field[cunt].val = &argument[at][sep + (uint64_t)HDY_STEP];
        cunt++;
    }

    *out_cunt = cunt;

    return LDG_ERR_AOK;
}

static uint32_t hdy_help(libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    const hdy_endpoint_t *endpoint = 0x0;
    const char *method = 0x0;
    uint64_t len = 0;
    uint32_t idx = 0;
    uint32_t res = 0;

    res = emit(sink, HDY_HELP_TOK_TEXT);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = emit(sink, HDY_HELP_PAD_TEXT); }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = emit(sink, HDY_HELP_ARGUMENT_TEXT); }

    for (idx = 0; res == LDG_ERR_AOK && hdy_endpoint_get(idx, &endpoint) == LDG_ERR_AOK; idx++)
    {
        method = HDY_METHOD_GET_TEXT;

        if (endpoint->put_ok == LDG_TRUTH_TRUE) { method = endpoint->get_ok == LDG_TRUTH_TRUE ? HDY_METHOD_BOTH_TEXT : HDY_METHOD_PUT_TEXT; }

        res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_HELP_ENDPOINT_FMT, endpoint->group, endpoint->op, method, endpoint->path);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = emit(sink, text); }
    }

    return res;
}

static uint32_t hdy_tok(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    uint32_t res = 0;

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_BARE) { return emit(sink, crosstalk2handy_api_tok_is(&ctx->api) == LDG_TRUTH_TRUE ? HDY_TOK_SET_TEXT : HDY_TOK_UNSET_TEXT); }

    if (LDG_UNLIKELY(argument_cunt != (uint32_t)HDY_ARGUMENT_CUNT_HD)) { return LDG_ERR_FUNC_ARG_INVALID; }

    res = crosstalk2handy_api_tok_set(&ctx->api, argument[HDY_ARGUMENT_HD]);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, HDY_TOK_SET_TEXT);
}

static uint32_t hdy_pad_state_emit(crosstalk2handy_hdy_ctx_t *ctx, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    crosstalk2handy_pad_status_t status = LDG_STRUCT_ZERO_INIT;
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;

    res = crosstalk2handy_pad_status_get(&ctx->pad, &status);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_PAD_STATE_FMT, (uint32_t)status.running, status.reports, status.sends, status.pos, status.last_res); }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = emit(sink, text); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK) || status.resp[0] == LDG_STR_TERM) { return res; }

    return emit(sink, status.resp);
}

static uint32_t hdy_pad_cap(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t cap = 0;
    uint32_t res = 0;

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_TAIL)
    {
        if (LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_TAIL], &cap) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

        res = crosstalk2handy_pad_cap_set(&ctx->pad, cap);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }
    }

    res = crosstalk2handy_pad_cap_get(&ctx->pad, &cap);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_PAD_CAP_FMT, cap); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, text);
}

static uint32_t hdy_pad_vibrate(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t lhs = (uint32_t)HDY_VIBRATE_OFF;
    uint32_t rhs = (uint32_t)HDY_VIBRATE_OFF;
    uint32_t res = 0;

    if (LDG_UNLIKELY(argument_cunt > (uint32_t)HDY_ARGUMENT_CUNT_PAIR)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (argument_cunt >= (uint32_t)HDY_ARGUMENT_CUNT_TAIL)
    {
        if (LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_TAIL], &lhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

        rhs = lhs;
    }

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_PAIR && LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_PAIR], &rhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(lhs > (uint32_t)HDY_VIBRATE_MAX || rhs > (uint32_t)HDY_VIBRATE_MAX)) { return LDG_ERR_RANGE; }

    res = crosstalk2handy_pad_vibrate_set(&ctx->pad, (uint8_t)lhs, (uint8_t)rhs);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_PAD_VIBRATE_FMT, lhs, rhs); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, text);
}

static uint32_t hdy_pad_clip(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t lhs = (uint32_t)HDY_HAPTIC_MAX;
    uint32_t rhs = (uint32_t)HDY_HAPTIC_MAX;
    uint32_t res = 0;

    if (LDG_UNLIKELY(argument_cunt < (uint32_t)HDY_ARGUMENT_CUNT_CLIP_PATH || argument_cunt > (uint32_t)HDY_ARGUMENT_CUNT_CLIP_EACH)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (argument_cunt >= (uint32_t)HDY_ARGUMENT_CUNT_CLIP_BOTH)
    {
        if (LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_CLIP_LHS], &lhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

        rhs = lhs;
    }

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_CLIP_EACH && LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_CLIP_RHS], &rhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(lhs > (uint32_t)HDY_HAPTIC_MAX || rhs > (uint32_t)HDY_HAPTIC_MAX)) { return LDG_ERR_RANGE; }

    res = crosstalk2handy_haptic_clip_play(&ctx->haptic, argument[HDY_ARGUMENT_CLIP_PATH], (uint8_t)lhs, (uint8_t)rhs);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_PAD_CLIP_FMT, lhs, rhs); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, text);
}

static uint32_t hdy_pad_haptic(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    char text[HDY_TEXT_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t freq = 0;
    uint32_t lhs = (uint32_t)HDY_HAPTIC_OFF;
    uint32_t rhs = (uint32_t)HDY_HAPTIC_OFF;
    uint32_t res = 0;

    if (LDG_UNLIKELY(argument_cunt != (uint32_t)HDY_ARGUMENT_CUNT_HD && argument_cunt != (uint32_t)HDY_ARGUMENT_CUNT_HAPTIC_BOTH && argument_cunt != (uint32_t)HDY_ARGUMENT_CUNT_HAPTIC_EACH)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (argument_cunt >= (uint32_t)HDY_ARGUMENT_CUNT_HAPTIC_BOTH)
    {
        if (LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_HAPTIC_FREQ], &freq) != LDG_ERR_AOK || ldg_str_to_dec(argument[HDY_ARGUMENT_HAPTIC_LHS], &lhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

        rhs = lhs;
    }

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_HAPTIC_EACH && LDG_UNLIKELY(ldg_str_to_dec(argument[HDY_ARGUMENT_HAPTIC_RHS], &rhs) != LDG_ERR_AOK)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(lhs > (uint32_t)HDY_HAPTIC_MAX || rhs > (uint32_t)HDY_HAPTIC_MAX)) { return LDG_ERR_RANGE; }

    res = crosstalk2handy_haptic_set(&ctx->haptic, freq, (uint8_t)lhs, (uint8_t)rhs);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(text, (uint64_t)sizeof(text), &len, HDY_PAD_HAPTIC_FMT, freq, lhs, rhs); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, text);
}

static uint32_t hdy_pad(crosstalk2handy_hdy_ctx_t *ctx, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    uint32_t res = 0;

    if (argument_cunt == (uint32_t)HDY_ARGUMENT_CUNT_BARE) { return hdy_pad_state_emit(ctx, emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_HAPTIC) == LDG_TRUTH_TRUE && argument_cunt > (uint32_t)HDY_ARGUMENT_HAPTIC_FREQ && ldg_parse_streq_is(argument[HDY_ARGUMENT_HAPTIC_FREQ], HDY_WORD_FILE) == LDG_TRUTH_TRUE) { return hdy_pad_clip(ctx, argument_cunt, argument, emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_HAPTIC) == LDG_TRUTH_TRUE) { return hdy_pad_haptic(ctx, argument_cunt, argument, emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_VIBRATE) == LDG_TRUTH_TRUE) { return hdy_pad_vibrate(ctx, argument_cunt, argument, emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_CAP) == LDG_TRUTH_TRUE && argument_cunt <= (uint32_t)HDY_ARGUMENT_CUNT_TAIL) { return hdy_pad_cap(ctx, argument_cunt, argument, emit, sink); }

    if (LDG_UNLIKELY(argument_cunt != (uint32_t)HDY_ARGUMENT_CUNT_HD)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_ON) == LDG_TRUTH_TRUE)
    {
        res = crosstalk2handy_pad_start(&ctx->pad, (uint8_t)CROSSTALK2HANDY_PAD_MODE_TILT);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        return emit(sink, HDY_PAD_ON_TEXT);
    }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_STROKE) == LDG_TRUTH_TRUE)
    {
        res = crosstalk2handy_pad_start(&ctx->pad, (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        return emit(sink, HDY_PAD_STROKE_TEXT);
    }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_STICK) == LDG_TRUTH_TRUE)
    {
        res = crosstalk2handy_pad_start(&ctx->pad, (uint8_t)CROSSTALK2HANDY_PAD_MODE_STICK);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        return emit(sink, HDY_PAD_STICK_TEXT);
    }

    if (LDG_UNLIKELY(ldg_parse_streq_is(argument[HDY_ARGUMENT_HD], HDY_WORD_OFF) != LDG_TRUTH_TRUE)) { return LDG_ERR_FUNC_ARG_INVALID; }

    res = crosstalk2handy_pad_stop(&ctx->pad);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return emit(sink, HDY_PAD_OFF_TEXT);
}

static uint32_t hdy_cmd_cb(void *user, uint32_t argument_cunt, char **argument, libresteam_mod_cmd_emit_cb_t emit, void *sink)
{
    crosstalk2handy_hdy_ctx_t *ctx = (crosstalk2handy_hdy_ctx_t *)user;
    crosstalk2handy_api_field_t field[CROSSTALK2HANDY_API_FIELD_MAX] = LDG_ARR_ZERO_INIT;
    const hdy_endpoint_t *endpoint = 0x0;
    uint32_t field_at = 0;
    uint32_t field_cunt = 0;
    uint32_t res = 0;
    uint8_t method = (uint8_t)CROSSTALK2HANDY_API_METHOD_GET;

    if (LDG_UNLIKELY(ctx == 0x0 || argument == 0x0 || emit == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(argument_cunt == 0 || argument[HDY_ARGUMENT_WORD] == 0x0)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_WORD], HDY_WORD_HELP) == LDG_TRUTH_TRUE) { return hdy_help(emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_WORD], HDY_WORD_TOK) == LDG_TRUTH_TRUE) { return hdy_tok(ctx, argument_cunt, argument, emit, sink); }

    if (ldg_parse_streq_is(argument[HDY_ARGUMENT_WORD], HDY_WORD_PAD) == LDG_TRUTH_TRUE) { return hdy_pad(ctx, argument_cunt, argument, emit, sink); }

    res = hdy_endpoint_find(argument_cunt, argument, &endpoint, &field_at);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = hdy_fields_take(argument_cunt, argument, field_at, field, (uint32_t)CROSSTALK2HANDY_API_FIELD_MAX, &field_cunt);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (endpoint->put_ok == LDG_TRUTH_TRUE && (field_cunt != 0 || endpoint->get_ok != LDG_TRUTH_TRUE)) { method = (uint8_t)CROSSTALK2HANDY_API_METHOD_PUT; }

    return crosstalk2handy_api_call(&ctx->api, method, endpoint->path, field, field_cunt, emit, sink);
}

static void hdy_tick_cb(void *user)
{
    crosstalk2handy_hdy_ctx_t *ctx = (crosstalk2handy_hdy_ctx_t *)user;
    const libresteam_mod_api_t *host = 0x0;
    uint32_t res = 0;
    uint8_t found = LDG_TRUTH_FALSE;

    if (LDG_UNLIKELY(ctx == 0x0)) { return; }

    host = (const libresteam_mod_api_t *)ctx->host;

    res = crosstalk2handy_devreg_tick(&ctx->devreg, &found);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { res = host->log(ctx->mod, HDY_LOG_TICK_FMT, res); }
    else if (found == LDG_TRUTH_TRUE && ctx->devreg_found != LDG_TRUTH_TRUE)
    {
        ctx->devreg_found = LDG_TRUTH_TRUE;
        res = host->log(ctx->mod, HDY_LOG_DEVREG_FOUND_FMT, (uint64_t)(uintptr_t)ctx->devreg.devreg);
    }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }

    res = crosstalk2handy_haptic_tick(&ctx->haptic);
    if (res == LDG_ERR_AOK) { return; }

    if (LDG_UNLIKELY(host->log(ctx->mod, HDY_LOG_TICK_FMT, res) != LDG_ERR_AOK)) { return; }
}

static void hdy_cleanup_cb(void *user)
{
    crosstalk2handy_hdy_ctx_t *ctx = (crosstalk2handy_hdy_ctx_t *)user;
    const libresteam_mod_api_t *host = 0x0;
    void *mod = 0x0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(ctx == 0x0)) { return; }

    host = (const libresteam_mod_api_t *)ctx->host;
    mod = ctx->mod;

    res = crosstalk2handy_haptic_shutdown(&ctx->haptic);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { res = host->log(mod, HDY_LOG_STOP_FMT, res); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }

    res = crosstalk2handy_pad_shutdown(&ctx->pad);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        res = host->log(mod, HDY_LOG_STOP_FMT, res);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }

        return;
    }

    res = crosstalk2handy_devreg_shutdown(&ctx->devreg);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { res = host->log(mod, HDY_LOG_STOP_FMT, res); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }

    res = crosstalk2handy_api_shutdown(&ctx->api);
    res = host->log(mod, HDY_LOG_STOP_FMT, res);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }

    res = ldg_mem_dealloc(ctx);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return; }
}

uint32_t crosstalk2handy_hdy_init(const void *host, void *mod)
{
    const libresteam_mod_api_t *api = (const libresteam_mod_api_t *)host;
    libresteam_mod_cmd_t cmd = LDG_STRUCT_ZERO_INIT;
    crosstalk2handy_hdy_ctx_t *ctx = 0x0;
    void *mem = 0x0;
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(host == 0x0 || mod == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(api->version != LIBRESTEAM_MOD_API_VERSION || api->size < (uint32_t)sizeof(*api))) { return LDG_ERR_UNSUPPORTED; }

    if (LDG_UNLIKELY(api->log == 0x0 || api->cleanup_reg == 0x0 || api->cmd_reg == 0x0 || api->tick_reg == 0x0)) { return LDG_ERR_UNSUPPORTED; }

    res = ldg_mem_alloc((uint64_t)sizeof(crosstalk2handy_hdy_ctx_t), &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        if (LDG_UNLIKELY(api->log(mod, HDY_LOG_ALLOC_FMT, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

        return res;
    }

    res = ldg_mem_zero(mem, (uint64_t)sizeof(crosstalk2handy_hdy_ctx_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        if (LDG_UNLIKELY(ldg_mem_dealloc(mem) != LDG_ERR_AOK)) { return LDG_ERR_MEM_BAD; }

        return res;
    }

    ctx = (crosstalk2handy_hdy_ctx_t *)mem;
    ctx->host = host;
    ctx->mod = mod;

    res = crosstalk2handy_api_init(&ctx->api);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        hdy_cleanup_cb(ctx);

        if (LDG_UNLIKELY(api->log(mod, HDY_LOG_API_INIT_FMT, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

        return res;
    }

    ret = crosstalk2handy_devreg_init(&ctx->devreg);

    res = api->log(mod, HDY_LOG_DEVREG_INIT_FMT, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        hdy_cleanup_cb(ctx);
        return res;
    }

    res = crosstalk2handy_pad_init(&ctx->pad, &ctx->api, &ctx->devreg, api->log, mod);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        hdy_cleanup_cb(ctx);

        if (LDG_UNLIKELY(api->log(mod, HDY_LOG_PAD_INIT_FMT, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

        return res;
    }

    res = crosstalk2handy_haptic_init(&ctx->haptic, api->log, mod);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        hdy_cleanup_cb(ctx);

        if (LDG_UNLIKELY(api->log(mod, HDY_LOG_HAPTIC_INIT_FMT, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

        return res;
    }

    res = api->cleanup_reg(mod, hdy_cleanup_cb, ctx);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        hdy_cleanup_cb(ctx);

        return res;
    }

    cmd.name = CROSSTALK2HANDY_HDY_CMD_NAME;
    cmd.desc = CROSSTALK2HANDY_HDY_CMD_DESC;
    cmd.words = CROSSTALK2HANDY_HDY_CMD_WORDS;
    cmd.cb = hdy_cmd_cb;
    cmd.user = ctx;

    res = api->cmd_reg(mod, &cmd);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = api->tick_reg(mod, hdy_tick_cb, ctx);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return api->log(mod, HDY_LOG_READY_FMT, CROSSTALK2HANDY_API_BASE_URL);
}
