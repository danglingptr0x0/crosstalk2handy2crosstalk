#include <stdint.h>

#include <dangling/core/bits.h>
#include <dangling/core/err.h>
#include <dangling/core/macros.h>
#include <dangling/io/hid.h>
#include <dangling/math/math.h>
#include <dangling/mem/alloc.h>
#include <dangling/mem/cpy.h>
#include <dangling/str/fmt.h>
#include <dangling/str/str.h>
#include <dangling/thread/pool.h>
#include <dangling/thread/sync.h>
#include <dangling/thread/yield.h>
#include <dangling/time/time.h>

#include "api/api.h"
#include "pad/pad.h"

#define PAD_VID 0x054C
#define PAD_PID 0x0CE6
#define PAD_LIST_CAP 16
#define PAD_WORKERS 2
#define PAD_STEP 1
#define PAD_REPORT_CAP 64
#define PAD_REPORT_ID_AT 0
#define PAD_REPORT_USB 0x01
#define PAD_REPORT_MIN 28
#define PAD_ACCEL_X_AT 22
#define PAD_ACCEL_Y_AT 24
#define PAD_ACCEL_Z_AT 26
#define PAD_SIGN_MIN 32768.0
#define PAD_SIGN_SPAN 65536.0
#define PAD_RD_TIMEOUT 50
#define PAD_SEND_INTERVAL 250
#define PAD_MOV_PER_POS 20
#define PAD_DEAD_BAND 2
#define PAD_SMOOTH 0.05
#define PAD_ROUND 0.5
#define PAD_TILT_DEADZONE (5.0 * LDG_MATH_DEG_TO_RAD)
#define PAD_PITCH_FLAT 0.0
#define PAD_POS_MID 50.0
#define PAD_POS_MIN 0.0
#define PAD_POS_MAX 100.0
#define PAD_POS_NONE UINT32_MAX
#define PAD_NUM_CAP 16
#define PAD_NUM_FMT "%u32"
#define PAD_PATH_MODE "/mode"
#define PAD_PATH_XPT "/hdsp/xpt"
#define PAD_PATH_SLIDE "/slide"
#define PAD_PATH_HAMP_VELOCITY "/hamp/velocity"
#define PAD_PATH_HAMP_START "/hamp/start"
#define PAD_PATH_HAMP_STOP "/hamp/stop"
#define PAD_FIELD_MODE "mode"
#define PAD_FIELD_POS "position"
#define PAD_FIELD_DURATION "duration"
#define PAD_FIELD_STOP "stopOnTarget"
#define PAD_FIELD_VELOCITY "velocity"
#define PAD_FIELD_MIN "min"
#define PAD_FIELD_MAX "max"
#define PAD_VAL_HAMP "0"
#define PAD_VAL_HDSP "2"
#define PAD_VAL_TRUE "true"
#define PAD_XPT_FIELDS 3
#define PAD_XPT_POS_AT 0
#define PAD_XPT_DURATION_AT 1
#define PAD_XPT_STOP_AT 2
#define PAD_SLIDE_FIELDS 2
#define PAD_SLIDE_MIN_AT 0
#define PAD_SLIDE_MAX_AT 1
#define PAD_BODY_FIELDS_NONE 0
#define PAD_STICK_LY_AT 2
#define PAD_STICK_TOP 255.0
#define PAD_STICK_CENTER 128.0
#define PAD_STICK_DEADZONE 8.0
#define PAD_STICK_RY_AT 4
#define PAD_BTN_AT 9
#define PAD_BTN_R3 0x80
#define PAD_AUTO_VELOCITY_START 5.0
#define PAD_AUTO_RATE 6.0
#define PAD_AUTO_DEADZONE 20.0
#define PAD_LOG_AUTO_FMT "pad: auto; on: %u32; velocity: %u32; err: %u32"
#define PAD_CAP_NONE 0
#define PAD_CAP_MAX 100
#define PAD_OUT_REPORT_LEN 48
#define PAD_OUT_REPORT_USB 0x02
#define PAD_OUT_ID_AT 0
#define PAD_OUT_FLAG0_AT 1
#define PAD_OUT_FLAG0_VIBRATE 0x03
#define PAD_OUT_RHS_AT 3
#define PAD_OUT_LHS_AT 4
#define PAD_VIBRATE_OFF 0
#define PAD_VIBRATE_REFRESH 500
#define PAD_LOG_VIBRATE_FMT "pad: vibrate; lhs: %u32; rhs: %u32; err: %u32"

typedef struct pad_auto
{
    double velocity;
    uint64_t last_at;
    uint64_t sent_at;
    uint32_t velocity_sent;
    uint8_t on;
    uint8_t r3_was;
    uint8_t pudding[2];
} pad_auto_t;

#define PAD_AXES 3
#define PAD_AXIS_X 0
#define PAD_AXIS_Y 1
#define PAD_AXIS_Z 2
#define PAD_GRAVITY_RAW 8192.0
#define PAD_GRAVITY 9.80665
#define PAD_GRAVITY_ALPHA 0.01
#define PAD_VERTICAL_ALPHA 0.3
#define PAD_CYCLE_ALPHA 0.5
#define PAD_HYSTERESIS 1.0
#define PAD_PERIOD_MIN 150
#define PAD_PERIOD_MAX 2000
#define PAD_IDLE 1500
#define PAD_LEN_SCALE 1000.0
#define PAD_FREQ_LOG_SCALE 1000.0
#define PAD_AMPLITUDE_TO_LEN 2.0
#define PAD_LEGS_PER_CYCLE 2.0
#define PAD_SPAN_SIDES 2.0
#define PAD_STROKE_LEN 125.0
#define PAD_LEN_MIN 15.0
#define PAD_SPEED_MAX 400.0
#define PAD_VELOCITY_MIN 1.0
#define PAD_FULL_SCALE 100.0
#define PAD_SENDER_TICK 200
#define PAD_CHANGE_MIN 3
#define PAD_SIGN_NONE 0
#define PAD_SIGN_POS 1
#define PAD_SIGN_NEG 2

#define PAD_LOG_LIST_FMT "pad: hid list; devices: %u32; err: %u32"
#define PAD_LOG_PICK_FMT "pad: hid pick; idx: %u32; bus: %u32; in len: %u32"
#define PAD_LOG_OPEN_FMT "pad: hid open; err: %u32"
#define PAD_LOG_MODE_FMT "pad: mode set; mode: %.7s; err: %u32"
#define PAD_LOG_FIRST_FMT "pad: first report; len: %u64; id: %u32"
#define PAD_LOG_END_FMT "pad: end; reports: %u64; sends: %u64; err: %u32"
#define PAD_LOG_SAMPLE_FMT "pad: sample; accel raw x: %u32; y: %u32; z: %u32; pos: %u32; sent pos: %u32; send err: %u32"
#define PAD_LOG_STROKE_FMT "pad: stroke; freq mhz: %u32; len mm: %u32; velocity: %u32; slide: %u32-%u32; run: %u32"
#define PAD_LOG_SENDER_FMT "pad: sender end; err: %u32"
#define PAD_LOG_RESP_FMT "pad: resp; body: %.191s"
#define PAD_SAMPLE_LOG_INTERVAL 1000
#define PAD_DEV_CAP 320
#define PAD_DEV_WAIT 4
#define PAD_LOG_DEV_PICK_FMT "pad: devreg pick; owner: %u64; id: %u32"
#define PAD_LOG_DEV_OPEN_FMT "pad: devreg open; err: %u32"

typedef struct pad_stroke_estimate
{
    double gravity[PAD_AXES];
    double vertical;
    double peak;
    double freq;
    double len;
    uint64_t cross_at;
    uint8_t gravity_has;
    uint8_t sign;
    uint8_t pudding[6];
} pad_stroke_estimate_t;

static uint32_t pad_emit_cb(void *sink, const char *text)
{
    crosstalk2handy_pad_t *pad = (crosstalk2handy_pad_t *)sink;
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(pad == 0x0 || text == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = pad->log(pad->mod, PAD_LOG_RESP_FMT, text);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = ldg_str_rbrcpy(pad->status.resp, text, (uint64_t)sizeof(pad->status.resp));
    if (ret == LDG_ERR_STR_TRUNC) { ret = LDG_ERR_AOK; }

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t pad_call(crosstalk2handy_pad_t *pad, const char *path, const crosstalk2handy_api_field_t *field, uint32_t field_cunt)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    ret = crosstalk2handy_api_call(pad->api, (uint8_t)CROSSTALK2HANDY_API_METHOD_PUT, path, field, field_cunt, pad_emit_cb, pad);

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->status.last_res = ret;
    pad->status.sends++;

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t pad_mode_set(crosstalk2handy_pad_t *pad, const char *mode)
{
    crosstalk2handy_api_field_t field = LDG_STRUCT_ZERO_INIT;
    uint32_t res = 0;
    uint32_t ret = 0;

    field.key = PAD_FIELD_MODE;
    field.val = mode;

    ret = pad_call(pad, PAD_PATH_MODE, &field, (uint32_t)PAD_STEP);

    res = pad->log(pad->mod, PAD_LOG_MODE_FMT, mode, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t pad_xpt_send(crosstalk2handy_pad_t *pad, uint32_t pos, uint32_t duration)
{
    crosstalk2handy_api_field_t field[PAD_XPT_FIELDS] = LDG_ARR_ZERO_INIT;
    char pos_text[PAD_NUM_CAP] = LDG_ARR_ZERO_INIT;
    char duration_text[PAD_NUM_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;

    res = ldg_str_fmt(pos_text, (uint64_t)sizeof(pos_text), &len, PAD_NUM_FMT, pos);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(duration_text, (uint64_t)sizeof(duration_text), &len, PAD_NUM_FMT, duration); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    field[PAD_XPT_POS_AT].key = PAD_FIELD_POS;
    field[PAD_XPT_POS_AT].val = pos_text;
    field[PAD_XPT_DURATION_AT].key = PAD_FIELD_DURATION;
    field[PAD_XPT_DURATION_AT].val = duration_text;
    field[PAD_XPT_STOP_AT].key = PAD_FIELD_STOP;
    field[PAD_XPT_STOP_AT].val = PAD_VAL_TRUE;

    return pad_call(pad, PAD_PATH_XPT, field, (uint32_t)PAD_XPT_FIELDS);
}

static uint32_t pad_slide_send(crosstalk2handy_pad_t *pad, uint32_t slide_min, uint32_t slide_max)
{
    crosstalk2handy_api_field_t field[PAD_SLIDE_FIELDS] = LDG_ARR_ZERO_INIT;
    char min_text[PAD_NUM_CAP] = LDG_ARR_ZERO_INIT;
    char max_text[PAD_NUM_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;

    res = ldg_str_fmt(min_text, (uint64_t)sizeof(min_text), &len, PAD_NUM_FMT, slide_min);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_str_fmt(max_text, (uint64_t)sizeof(max_text), &len, PAD_NUM_FMT, slide_max); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    field[PAD_SLIDE_MIN_AT].key = PAD_FIELD_MIN;
    field[PAD_SLIDE_MIN_AT].val = min_text;
    field[PAD_SLIDE_MAX_AT].key = PAD_FIELD_MAX;
    field[PAD_SLIDE_MAX_AT].val = max_text;

    return pad_call(pad, PAD_PATH_SLIDE, field, (uint32_t)PAD_SLIDE_FIELDS);
}

static uint32_t pad_hamp_velocity_send(crosstalk2handy_pad_t *pad, uint32_t velocity)
{
    crosstalk2handy_api_field_t field = LDG_STRUCT_ZERO_INIT;
    char velocity_text[PAD_NUM_CAP] = LDG_ARR_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;

    res = ldg_str_fmt(velocity_text, (uint64_t)sizeof(velocity_text), &len, PAD_NUM_FMT, velocity);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    field.key = PAD_FIELD_VELOCITY;
    field.val = velocity_text;

    return pad_call(pad, PAD_PATH_HAMP_VELOCITY, &field, (uint32_t)PAD_STEP);
}

static uint32_t pad_axis_get(const uint8_t *report, uint32_t at, double *out)
{
    double val = (double)((uint32_t)report[at] | ((uint32_t)report[at + (uint32_t)PAD_STEP] << LDG_BYTE_BITS));

    *out = 0;

    if (val >= PAD_SIGN_MIN) { val = val - PAD_SIGN_SPAN; }

    *out = val;

    return LDG_ERR_AOK;
}

static uint32_t pad_stick_pos_compute(const uint8_t *report, double *out)
{
    double stick = (double)report[PAD_STICK_LY_AT];

    *out = PAD_POS_MID;

    if (ldg_math_abs_get(stick - PAD_STICK_CENTER) <= PAD_STICK_DEADZONE) { return LDG_ERR_AOK; }

    *out = (PAD_STICK_TOP - stick) / PAD_STICK_TOP * PAD_POS_MAX;

    return LDG_ERR_AOK;
}

static uint32_t pad_pos_compute(const uint8_t *report, uint8_t mode, double *out)
{
    double accel_y = 0;
    double accel_z = 0;
    double pitch = 0;
    double pos = 0;
    uint32_t res = 0;

    *out = PAD_POS_MID;

    if (mode == (uint8_t)CROSSTALK2HANDY_PAD_MODE_STICK) { return pad_stick_pos_compute(report, out); }

    res = pad_axis_get(report, (uint32_t)PAD_ACCEL_Y_AT, &accel_y);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_axis_get(report, (uint32_t)PAD_ACCEL_Z_AT, &accel_z); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pitch = ldg_math_arctan2_get(accel_z, accel_y);

    if (pitch > PAD_TILT_DEADZONE) { pitch = pitch - PAD_TILT_DEADZONE; }
    else if (pitch + PAD_TILT_DEADZONE < PAD_PITCH_FLAT) { pitch = pitch + PAD_TILT_DEADZONE; }
    else { pitch = PAD_PITCH_FLAT; }

    pos = PAD_POS_MID + PAD_POS_MID * pitch / (LDG_MATH_QUARTER_PI - PAD_TILT_DEADZONE);

    if (pos < PAD_POS_MIN) { pos = PAD_POS_MIN; }

    if (pos > PAD_POS_MAX) { pos = PAD_POS_MAX; }

    *out = pos;

    return LDG_ERR_AOK;
}

static uint8_t pad_stopping_is(crosstalk2handy_pad_t *pad)
{
    uint8_t stopping = LDG_TRUTH_FALSE;
    uint32_t res = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return (uint8_t)res; }

    stopping = pad->stopping;

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return (uint8_t)res; }

    return stopping == LDG_TRUTH_TRUE ? LDG_TRUTH_TRUE : LDG_TRUTH_FALSE;
}

static uint32_t pad_report_take(crosstalk2handy_pad_t *pad, uint32_t pos)
{
    uint32_t res = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->status.reports++;
    pad->status.pos = pos;

    return ldg_mut_unlock(&pad->mut);
}

static uint32_t pad_report_rd(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid, uint8_t *report, uint8_t *first_seen, uint8_t *out_ok)
{
    uint64_t got = 0;
    uint32_t res = 0;

    *out_ok = LDG_TRUTH_FALSE;

    if (pad->dev_on == LDG_TRUTH_TRUE)
    {
        res = pad->devreg->rd(pad->devreg->devreg, pad->dev_link, report, (uint64_t)PAD_REPORT_CAP, &got);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (got == 0) { return ldg_thread_yield((uint64_t)PAD_DEV_WAIT * (uint64_t)LDG_NS_PER_MS); }
    }
    else
    {
        res = ldg_io_hid_rd(hid, report, (uint64_t)PAD_REPORT_CAP, (uint64_t)PAD_RD_TIMEOUT, &got);
        if (res == LDG_ERR_TIMEOUT) { return LDG_ERR_AOK; }

        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }
    }

    if (*first_seen != LDG_TRUTH_TRUE)
    {
        *first_seen = LDG_TRUTH_TRUE;

        if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_FIRST_FMT, got, (uint32_t)report[PAD_REPORT_ID_AT]) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }
    }

    if (got < (uint64_t)PAD_REPORT_MIN || report[PAD_REPORT_ID_AT] != (uint8_t)PAD_REPORT_USB) { return LDG_ERR_AOK; }

    *out_ok = LDG_TRUTH_TRUE;

    return LDG_ERR_AOK;
}

static uint32_t pad_vibrate_wr(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid, uint8_t lhs, uint8_t rhs, uint8_t note)
{
    uint8_t out[PAD_OUT_REPORT_LEN] = LDG_ARR_ZERO_INIT;
    uint64_t sent = 0;
    uint32_t res = 0;

    out[PAD_OUT_ID_AT] = (uint8_t)PAD_OUT_REPORT_USB;
    out[PAD_OUT_FLAG0_AT] = (uint8_t)PAD_OUT_FLAG0_VIBRATE;
    out[PAD_OUT_RHS_AT] = rhs;
    out[PAD_OUT_LHS_AT] = lhs;

    if (pad->dev_on == LDG_TRUTH_TRUE) { res = pad->devreg->wr(pad->devreg->devreg, pad->dev_link, out, (uint64_t)sizeof(out), &sent); }
    else { res = ldg_io_hid_wr(hid, out, (uint64_t)sizeof(out), &sent); }

    if (note == LDG_TRUTH_TRUE && LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_VIBRATE_FMT, (uint32_t)lhs, (uint32_t)rhs, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

    return res;
}

static uint32_t pad_vibrate_apply(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid)
{
    uint64_t stamp = 0;
    uint64_t now = 0;
    uint32_t res = 0;
    uint8_t dirty = LDG_TRUTH_FALSE;
    uint8_t lhs = 0;
    uint8_t rhs = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    dirty = pad->vibrate_dirty;
    lhs = pad->vibrate_lhs;
    rhs = pad->vibrate_rhs;
    pad->vibrate_dirty = LDG_TRUTH_FALSE;

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_time_monotonic_ns_get(&stamp);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    now = stamp / (uint64_t)LDG_NS_PER_MS;

    if (dirty != LDG_TRUTH_TRUE && ((lhs == (uint8_t)PAD_VIBRATE_OFF && rhs == (uint8_t)PAD_VIBRATE_OFF) || now - pad->vibrate_at < (uint64_t)PAD_VIBRATE_REFRESH)) { return LDG_ERR_AOK; }

    pad->vibrate_at = now;

    res = pad_vibrate_wr(pad, hid, lhs, rhs, dirty);

    return res == LDG_ERR_IO_WR ? res : LDG_ERR_AOK;
}

static uint32_t pad_now_get(uint64_t *out)
{
    uint64_t stamp = 0;
    uint32_t res = 0;

    *out = 0;

    res = ldg_time_monotonic_ns_get(&stamp);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out = stamp / (uint64_t)LDG_NS_PER_MS;

    return LDG_ERR_AOK;
}

static uint32_t pad_cap_rd(crosstalk2handy_pad_t *pad, double *out)
{
    uint32_t res = 0;

    *out = PAD_FULL_SCALE;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (pad->velocity_cap != (uint32_t)PAD_CAP_NONE) { *out = (double)pad->velocity_cap; }

    return ldg_mut_unlock(&pad->mut);
}

static uint32_t pad_auto_toggle(crosstalk2handy_pad_t *pad, pad_auto_t *state, uint64_t now, uint8_t *out_off)
{
    uint32_t want = (uint32_t)(state->velocity + PAD_ROUND);
    uint32_t res = 0;

    if (state->on != LDG_TRUTH_TRUE)
    {
        res = pad_mode_set(pad, PAD_VAL_HAMP);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_hamp_velocity_send(pad, want); }

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_call(pad, PAD_PATH_HAMP_START, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE); }

        if (LDG_LIKELY(res == LDG_ERR_AOK))
        {
            state->on = LDG_TRUTH_TRUE;
            state->velocity_sent = want;
            state->sent_at = now;
        }
    }
    else
    {
        res = pad_call(pad, PAD_PATH_HAMP_STOP, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_mode_set(pad, PAD_VAL_HDSP); }

        if (LDG_LIKELY(res == LDG_ERR_AOK))
        {
            state->on = LDG_TRUTH_FALSE;
            *out_off = LDG_TRUTH_TRUE;
        }
    }

    if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_AUTO_FMT, (uint32_t)state->on, want, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

    return res;
}

static uint32_t pad_auto_step(crosstalk2handy_pad_t *pad, const uint8_t *report, uint64_t now, pad_auto_t *state, uint8_t *out_off)
{
    double stick = (double)report[PAD_STICK_RY_AT];
    double tilt = 0;
    double cap = PAD_FULL_SCALE;
    uint64_t dt = 0;
    uint32_t want = 0;
    uint32_t gap = 0;
    uint32_t res = LDG_ERR_AOK;
    uint8_t r3 = (report[PAD_BTN_AT] & (uint8_t)PAD_BTN_R3) != 0 ? LDG_TRUTH_TRUE : LDG_TRUTH_FALSE;

    *out_off = LDG_TRUTH_FALSE;

    if (r3 == LDG_TRUTH_TRUE && state->r3_was != LDG_TRUTH_TRUE) { res = pad_auto_toggle(pad, state, now, out_off); }

    state->r3_was = r3;

    if (state->last_at != 0) { dt = now - state->last_at; }

    state->last_at = now;

    if (ldg_math_abs_get(stick - PAD_STICK_CENTER) > PAD_AUTO_DEADZONE)
    {
        tilt = (PAD_STICK_CENTER - stick) / PAD_STICK_CENTER;
        state->velocity = state->velocity + tilt * ldg_math_abs_get(tilt) * PAD_AUTO_RATE * (double)dt / (double)LDG_MS_PER_SEC;
    }

    if (LDG_UNLIKELY(pad_cap_rd(pad, &cap) != LDG_ERR_AOK)) { cap = PAD_FULL_SCALE; }

    if (state->velocity > cap) { state->velocity = cap; }

    if (state->velocity < PAD_VELOCITY_MIN) { state->velocity = PAD_VELOCITY_MIN; }

    if (res == LDG_ERR_AOK && state->on == LDG_TRUTH_TRUE)
    {
        want = (uint32_t)(state->velocity + PAD_ROUND);
        gap = want > state->velocity_sent ? want - state->velocity_sent : state->velocity_sent - want;

        if (now - state->sent_at >= (uint64_t)PAD_SEND_INTERVAL && gap >= (uint32_t)PAD_CHANGE_MIN)
        {
            state->sent_at = now;

            res = pad_hamp_velocity_send(pad, want);
            if (res == LDG_ERR_AOK) { state->velocity_sent = want; }
        }
    }

    return res == LDG_ERR_IO_WR ? res : LDG_ERR_AOK;
}

static uint32_t pad_pos_loop_run(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid, uint8_t mode)
{
    pad_auto_t auto_state = LDG_STRUCT_ZERO_INIT;
    uint8_t auto_off = LDG_TRUTH_FALSE;
    uint8_t report[PAD_REPORT_CAP] = LDG_ARR_ZERO_INIT;
    double fresh = 0;
    uint64_t now = 0;
    uint64_t sent_at = 0;
    uint64_t logged_at = 0;
    uint32_t sent_pos = PAD_POS_NONE;
    uint32_t send_res = LDG_ERR_AOK;
    uint32_t want = 0;
    uint32_t gap = 0;
    uint32_t hold = (uint32_t)PAD_SEND_INTERVAL;
    uint32_t res = 0;
    uint8_t pos_has = LDG_TRUTH_FALSE;
    uint8_t first_seen = LDG_TRUTH_FALSE;
    uint8_t report_ok = LDG_TRUTH_FALSE;

    auto_state.velocity = PAD_AUTO_VELOCITY_START;

    while (pad_stopping_is(pad) == LDG_TRUTH_FALSE)
    {
        res = pad_vibrate_apply(pad, hid);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_report_rd(pad, hid, report, &first_seen, &report_ok); }

        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (report_ok != LDG_TRUTH_TRUE) { continue; }

        if (mode == (uint8_t)CROSSTALK2HANDY_PAD_MODE_STICK)
        {
            res = pad_now_get(&now);
            if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_auto_step(pad, report, now, &auto_state, &auto_off); }

            if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

            if (auto_off == LDG_TRUTH_TRUE) { sent_pos = PAD_POS_NONE; }

            if (auto_state.on == LDG_TRUTH_TRUE) { continue; }
        }

        res = pad_pos_compute(report, mode, &fresh);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (pos_has != LDG_TRUTH_TRUE) { pad->pos = fresh; }
        else { pad->pos = pad->pos + PAD_SMOOTH * (fresh - pad->pos); }

        pos_has = LDG_TRUTH_TRUE;
        want = (uint32_t)(pad->pos + PAD_ROUND);

        res = pad_report_take(pad, want);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        res = pad_now_get(&now);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (now - logged_at >= (uint64_t)PAD_SAMPLE_LOG_INTERVAL)
        {
            logged_at = now;

            if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_SAMPLE_FMT, (uint32_t)report[PAD_ACCEL_X_AT] | ((uint32_t)report[PAD_ACCEL_X_AT + PAD_STEP] << LDG_BYTE_BITS), (uint32_t)report[PAD_ACCEL_Y_AT] | ((uint32_t)report[PAD_ACCEL_Y_AT + PAD_STEP] << LDG_BYTE_BITS), (uint32_t)report[PAD_ACCEL_Z_AT] | ((uint32_t)report[PAD_ACCEL_Z_AT + PAD_STEP] << LDG_BYTE_BITS), want, sent_pos, send_res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }
        }

        if (now - sent_at < (uint64_t)hold) { continue; }

        gap = want > sent_pos ? want - sent_pos : sent_pos - want;

        if (sent_pos != PAD_POS_NONE && gap < (uint32_t)PAD_DEAD_BAND) { continue; }

        if (sent_pos == PAD_POS_NONE) { gap = (uint32_t)PAD_POS_MAX; }

        hold = gap * (uint32_t)PAD_MOV_PER_POS;
        if (hold < (uint32_t)PAD_SEND_INTERVAL) { hold = (uint32_t)PAD_SEND_INTERVAL; }

        sent_at = now;
        sent_pos = want;

        send_res = pad_xpt_send(pad, want, hold);
        if (LDG_UNLIKELY(send_res == LDG_ERR_IO_WR)) { return send_res; }
    }

    if (auto_state.on == LDG_TRUTH_TRUE) { return pad_call(pad, PAD_PATH_HAMP_STOP, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE); }

    return LDG_ERR_AOK;
}

static uint32_t pad_stroke_tgt_set(crosstalk2handy_pad_t *pad, const pad_stroke_estimate_t *estimate, uint64_t now)
{
    crosstalk2handy_pad_stroke_t tgt = LDG_STRUCT_ZERO_INIT;
    double len = estimate->len;
    double span = 0;
    double velocity = 0;
    double cap = PAD_FULL_SCALE;
    uint32_t res = 0;

    res = pad_cap_rd(pad, &cap);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (estimate->freq > 0 && estimate->cross_at != 0 && now - estimate->cross_at <= (uint64_t)PAD_IDLE) { tgt.run = LDG_TRUTH_TRUE; }

    if (len < PAD_LEN_MIN) { len = PAD_LEN_MIN; }

    if (len > PAD_STROKE_LEN) { len = PAD_STROKE_LEN; }

    span = len / PAD_STROKE_LEN * PAD_FULL_SCALE;
    velocity = PAD_LEGS_PER_CYCLE * len * estimate->freq / PAD_SPEED_MAX * PAD_FULL_SCALE;

    if (velocity > cap) { velocity = cap; }

    if (velocity < PAD_VELOCITY_MIN) { velocity = PAD_VELOCITY_MIN; }

    tgt.velocity = (uint32_t)(velocity + PAD_ROUND);
    tgt.slide_min = (uint32_t)(PAD_POS_MID - span / PAD_SPAN_SIDES + PAD_ROUND);
    tgt.slide_max = (uint32_t)(PAD_POS_MID + span / PAD_SPAN_SIDES + PAD_ROUND);
    tgt.freq = (uint32_t)(estimate->freq * PAD_FREQ_LOG_SCALE + PAD_ROUND);
    tgt.len = (uint32_t)(len + PAD_ROUND);

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->stroke = tgt;
    pad->status.reports++;
    pad->status.pos = tgt.velocity;

    return ldg_mut_unlock(&pad->mut);
}

static uint32_t pad_stroke_feed(crosstalk2handy_pad_t *pad, pad_stroke_estimate_t *estimate, const uint8_t *report, uint64_t now)
{
    double accel[PAD_AXES] = LDG_ARR_ZERO_INIT;
    double gravity_norm = 0;
    double vertical = 0;
    double freq = 0;
    double omega = 0;
    double len = 0;
    uint64_t period = 0;
    uint32_t idx = 0;
    uint32_t res = 0;
    uint8_t crossed = LDG_TRUTH_FALSE;

    res = pad_axis_get(report, (uint32_t)PAD_ACCEL_X_AT, &accel[PAD_AXIS_X]);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_axis_get(report, (uint32_t)PAD_ACCEL_Y_AT, &accel[PAD_AXIS_Y]); }

    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_axis_get(report, (uint32_t)PAD_ACCEL_Z_AT, &accel[PAD_AXIS_Z]); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    for (idx = 0; idx < (uint32_t)PAD_AXES; idx++) { if (estimate->gravity_has != LDG_TRUTH_TRUE) { estimate->gravity[idx] = accel[idx]; }
        else { estimate->gravity[idx] = estimate->gravity[idx] + PAD_GRAVITY_ALPHA * (accel[idx] - estimate->gravity[idx]); } }

    estimate->gravity_has = LDG_TRUTH_TRUE;

    for (idx = 0; idx < (uint32_t)PAD_AXES; idx++) { gravity_norm = gravity_norm + estimate->gravity[idx] * estimate->gravity[idx]; }

    gravity_norm = ldg_math_sqrt_get(gravity_norm);
    if (gravity_norm <= 0) { return LDG_ERR_AOK; }

    for (idx = 0; idx < (uint32_t)PAD_AXES; idx++) { vertical = vertical + (accel[idx] - estimate->gravity[idx]) * estimate->gravity[idx]; }

    vertical = vertical / gravity_norm * PAD_GRAVITY / PAD_GRAVITY_RAW;
    estimate->vertical = estimate->vertical + PAD_VERTICAL_ALPHA * (vertical - estimate->vertical);

    if (ldg_math_abs_get(estimate->vertical) > estimate->peak) { estimate->peak = ldg_math_abs_get(estimate->vertical); }

    if (estimate->vertical > PAD_HYSTERESIS)
    {
        if (estimate->sign == (uint8_t)PAD_SIGN_NEG) { crossed = LDG_TRUTH_TRUE; }

        estimate->sign = (uint8_t)PAD_SIGN_POS;
    }
    else if (estimate->vertical + PAD_HYSTERESIS < 0) { estimate->sign = (uint8_t)PAD_SIGN_NEG; }

    if (crossed == LDG_TRUTH_TRUE)
    {
        period = now - estimate->cross_at;

        if (estimate->cross_at != 0 && period >= (uint64_t)PAD_PERIOD_MIN && period <= (uint64_t)PAD_PERIOD_MAX)
        {
            freq = (double)LDG_MS_PER_SEC / (double)period;
            omega = LDG_MATH_TAU * freq;
            len = PAD_AMPLITUDE_TO_LEN * estimate->peak / (omega * omega) * PAD_LEN_SCALE;

            if (estimate->freq <= 0)
            {
                estimate->freq = freq;
                estimate->len = len;
            }
            else
            {
                estimate->freq = estimate->freq + PAD_CYCLE_ALPHA * (freq - estimate->freq);
                estimate->len = estimate->len + PAD_CYCLE_ALPHA * (len - estimate->len);
            }
        }

        estimate->cross_at = now;
        estimate->peak = 0;
    }

    return pad_stroke_tgt_set(pad, estimate, now);
}

static uint32_t pad_stroke_loop_run(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid)
{
    uint8_t report[PAD_REPORT_CAP] = LDG_ARR_ZERO_INIT;
    pad_stroke_estimate_t estimate = LDG_STRUCT_ZERO_INIT;
    crosstalk2handy_pad_stroke_t tgt = LDG_STRUCT_ZERO_INIT;
    uint64_t now = 0;
    uint64_t logged_at = 0;
    uint32_t res = 0;
    uint8_t first_seen = LDG_TRUTH_FALSE;
    uint8_t report_ok = LDG_TRUTH_FALSE;

    estimate.sign = (uint8_t)PAD_SIGN_NONE;

    while (pad_stopping_is(pad) == LDG_TRUTH_FALSE)
    {
        res = pad_vibrate_apply(pad, hid);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_report_rd(pad, hid, report, &first_seen, &report_ok); }

        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (report_ok != LDG_TRUTH_TRUE) { continue; }

        res = pad_now_get(&now);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        res = pad_stroke_feed(pad, &estimate, report, now);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (now - logged_at < (uint64_t)PAD_SAMPLE_LOG_INTERVAL) { continue; }

        logged_at = now;

        res = ldg_mut_lock(&pad->mut);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        tgt = pad->stroke;

        res = ldg_mut_unlock(&pad->mut);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_STROKE_FMT, tgt.freq, tgt.len, tgt.velocity, tgt.slide_min, tgt.slide_max, (uint32_t)tgt.run) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }
    }

    return LDG_ERR_AOK;
}

static uint32_t pad_stroke_send(crosstalk2handy_pad_t *pad, const crosstalk2handy_pad_stroke_t *tgt, crosstalk2handy_pad_stroke_t *sent, uint8_t *live)
{
    uint32_t gap_min = 0;
    uint32_t gap_max = 0;
    uint32_t gap_velocity = 0;
    uint32_t res = LDG_ERR_AOK;

    if (tgt->run != LDG_TRUTH_TRUE)
    {
        if (*live != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

        res = pad_call(pad, PAD_PATH_HAMP_STOP, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE);
        if (res == LDG_ERR_AOK) { *live = LDG_TRUTH_FALSE; }

        return res;
    }

    gap_min = tgt->slide_min > sent->slide_min ? tgt->slide_min - sent->slide_min : sent->slide_min - tgt->slide_min;
    gap_max = tgt->slide_max > sent->slide_max ? tgt->slide_max - sent->slide_max : sent->slide_max - tgt->slide_max;
    gap_velocity = tgt->velocity > sent->velocity ? tgt->velocity - sent->velocity : sent->velocity - tgt->velocity;

    if (*live != LDG_TRUTH_TRUE || gap_min >= (uint32_t)PAD_CHANGE_MIN || gap_max >= (uint32_t)PAD_CHANGE_MIN)
    {
        res = pad_slide_send(pad, tgt->slide_min, tgt->slide_max);
        if (LDG_UNLIKELY(res == LDG_ERR_IO_WR)) { return res; }

        if (res == LDG_ERR_AOK)
        {
            sent->slide_min = tgt->slide_min;
            sent->slide_max = tgt->slide_max;
        }
    }

    if (*live != LDG_TRUTH_TRUE || gap_velocity >= (uint32_t)PAD_CHANGE_MIN)
    {
        res = pad_hamp_velocity_send(pad, tgt->velocity);
        if (LDG_UNLIKELY(res == LDG_ERR_IO_WR)) { return res; }

        if (res == LDG_ERR_AOK) { sent->velocity = tgt->velocity; }
    }

    if (*live == LDG_TRUTH_TRUE) { return res; }

    res = pad_call(pad, PAD_PATH_HAMP_START, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE);
    if (res == LDG_ERR_AOK) { *live = LDG_TRUTH_TRUE; }

    return res;
}

static uint32_t pad_sender_end_set(crosstalk2handy_pad_t *pad, uint32_t end_res)
{
    uint32_t res = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->sender_live = LDG_TRUTH_FALSE;

    if (end_res != LDG_ERR_AOK) { pad->stopping = LDG_TRUTH_TRUE; }

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return pad->log(pad->mod, PAD_LOG_SENDER_FMT, end_res);
}

static uint32_t pad_sender_run(uint32_t worker_id, void *arg)
{
    crosstalk2handy_pad_t *pad = (crosstalk2handy_pad_t *)arg;
    crosstalk2handy_pad_stroke_t tgt = LDG_STRUCT_ZERO_INIT;
    crosstalk2handy_pad_stroke_t sent = LDG_STRUCT_ZERO_INIT;
    uint32_t res = 0;
    uint32_t wait_res = 0;
    uint8_t live = LDG_TRUTH_FALSE;
    uint8_t done = LDG_TRUTH_FALSE;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(worker_id >= (uint32_t)PAD_WORKERS)) { return LDG_ERR_FUNC_ARG_INVALID; }

    res = pad_mode_set(pad, PAD_VAL_HAMP);

    while (res == LDG_ERR_AOK)
    {
        res = ldg_mut_lock(&pad->mut);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { break; }

        wait_res = ldg_cond_timedwait(&pad->cond, &pad->mut, (uint64_t)PAD_SENDER_TICK);
        done = pad->stopping == LDG_TRUTH_TRUE || pad->status.running != LDG_TRUTH_TRUE ? LDG_TRUTH_TRUE : LDG_TRUTH_FALSE;
        tgt = pad->stroke;

        res = ldg_mut_unlock(&pad->mut);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { break; }

        if (LDG_UNLIKELY(wait_res != LDG_ERR_AOK && wait_res != LDG_ERR_TIMEOUT))
        {
            res = wait_res;
            break;
        }

        if (done == LDG_TRUTH_TRUE) { break; }

        res = pad_stroke_send(pad, &tgt, &sent, &live);
        if (res != LDG_ERR_IO_WR) { res = LDG_ERR_AOK; }
    }

    if (live == LDG_TRUTH_TRUE && pad_call(pad, PAD_PATH_HAMP_STOP, 0x0, (uint32_t)PAD_BODY_FIELDS_NONE) != LDG_ERR_AOK && res == LDG_ERR_AOK) { res = LDG_ERR_NET_SEND; }

    return pad_sender_end_set(pad, res);
}

static uint32_t pad_end_set(crosstalk2handy_pad_t *pad, uint32_t end_res)
{
    uint64_t reports = 0;
    uint64_t sends = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->status.running = LDG_TRUTH_FALSE;

    if (end_res != LDG_ERR_AOK) { pad->status.last_res = end_res; }

    reports = pad->status.reports;
    sends = pad->status.sends;

    ret = ldg_cond_bcast(&pad->cond);

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = pad->log(pad->mod, PAD_LOG_END_FMT, reports, sends, end_res);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t pad_path_find(crosstalk2handy_pad_t *pad, char *path, uint64_t cap)
{
    ldg_io_hid_info_t info[PAD_LIST_CAP] = LDG_ARR_ZERO_INIT;
    uint32_t cunt = 0;
    uint32_t idx = 0;
    uint32_t pick = UINT32_MAX;
    uint32_t res = 0;

    path[0] = LDG_STR_TERM;

    res = ldg_io_hid_list(info, (uint32_t)PAD_LIST_CAP, &cunt);
    if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_LIST_FMT, cunt, res) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK && res != LDG_ERR_FULL)) { return res; }

    if (cunt > (uint32_t)PAD_LIST_CAP) { cunt = (uint32_t)PAD_LIST_CAP; }

    for (idx = 0; idx < cunt; idx++)
    {
        if (info[idx].vid != (uint16_t)PAD_VID || info[idx].pid != (uint16_t)PAD_PID) { continue; }

        if (pick == UINT32_MAX || info[idx].bus == (uint8_t)LDG_IO_HID_BUS_USB) { pick = idx; }
    }

    if (LDG_UNLIKELY(pick == UINT32_MAX)) { return LDG_ERR_NOT_FOUND; }

    if (LDG_UNLIKELY(pad->log(pad->mod, PAD_LOG_PICK_FMT, pick, (uint32_t)info[pick].bus, (uint32_t)info[pick].in_len) != LDG_ERR_AOK)) { return LDG_ERR_IO_WR; }

    if (LDG_UNLIKELY(info[pick].bus != (uint8_t)LDG_IO_HID_BUS_USB)) { return LDG_ERR_UNSUPPORTED; }

    return ldg_str_rbrcpy(path, info[pick].path, cap);
}

static uint32_t pad_vibrate_off(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid)
{
    uint32_t res = 0;
    uint8_t live = LDG_TRUTH_FALSE;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    live = pad->vibrate_lhs != (uint8_t)PAD_VIBRATE_OFF || pad->vibrate_rhs != (uint8_t)PAD_VIBRATE_OFF ? LDG_TRUTH_TRUE : LDG_TRUTH_FALSE;

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK) || live != LDG_TRUTH_TRUE) { return res; }

    return pad_vibrate_wr(pad, hid, (uint8_t)PAD_VIBRATE_OFF, (uint8_t)PAD_VIBRATE_OFF, LDG_TRUTH_TRUE);
}

static uint32_t pad_mode_get(crosstalk2handy_pad_t *pad, uint8_t *out)
{
    uint32_t res = 0;

    *out = 0;

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out = pad->status.mode;

    return ldg_mut_unlock(&pad->mut);
}

static uint32_t pad_dev_pick(crosstalk2handy_pad_t *pad, uint64_t *out_owner, uint32_t *out_id)
{
    const crosstalk2handy_devreg_info_t *info = 0x0;
    uint32_t cunt = 0;
    uint32_t idx = 0;
    uint32_t pick = UINT32_MAX;
    uint32_t res = 0;

    *out_owner = (uint64_t)CROSSTALK2HANDY_DEVREG_OWNER_LOCAL;
    *out_id = UINT32_MAX;

    res = pad->devreg->list(pad->devreg->devreg, pad->dev_info, (uint32_t)PAD_DEV_CAP, &cunt);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK && res != LDG_ERR_FULL)) { return res; }

    if (cunt > (uint32_t)PAD_DEV_CAP) { cunt = (uint32_t)PAD_DEV_CAP; }

    for (idx = 0; idx < cunt; idx++)
    {
        info = &pad->dev_info[idx];

        if (info->kind != (uint32_t)CROSSTALK2HANDY_DEVREG_KIND_HID || info->vid != (uint16_t)PAD_VID || info->pid != (uint16_t)PAD_PID) { continue; }

        if (pick == UINT32_MAX || info->owner == (uint64_t)CROSSTALK2HANDY_DEVREG_OWNER_LOCAL) { pick = idx; }
    }

    if (LDG_UNLIKELY(pick == UINT32_MAX)) { return LDG_ERR_NOT_FOUND; }

    *out_owner = pad->dev_info[pick].owner;
    *out_id = pad->dev_info[pick].id;

    return pad->log(pad->mod, PAD_LOG_DEV_PICK_FMT, *out_owner, *out_id);
}

static uint32_t pad_dev_open(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid)
{
    char path[LDG_IO_HID_PATH_MAX] = LDG_ARR_ZERO_INIT;
    uint64_t owner = 0;
    uint32_t id = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    pad->dev_on = LDG_TRUTH_FALSE;

    if (pad->devreg != 0x0 && pad->devreg->found == LDG_TRUTH_TRUE)
    {
        ret = pad_dev_pick(pad, &owner, &id);
        if (ret == LDG_ERR_AOK) { ret = pad->devreg->open(pad->devreg->devreg, owner, id, &pad->dev_link); }

        res = pad->log(pad->mod, PAD_LOG_DEV_OPEN_FMT, ret);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (ret == LDG_ERR_AOK)
        {
            pad->dev_on = LDG_TRUTH_TRUE;
            return LDG_ERR_AOK;
        }
    }

    res = pad_path_find(pad, path, (uint64_t)sizeof(path));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = ldg_io_hid_open(path, hid);

    res = pad->log(pad->mod, PAD_LOG_OPEN_FMT, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t pad_dev_close(crosstalk2handy_pad_t *pad, ldg_io_hid_t *hid)
{
    if (pad->dev_on != LDG_TRUTH_TRUE) { return ldg_io_hid_close(hid); }

    pad->dev_on = LDG_TRUTH_FALSE;

    return pad->devreg->close(pad->devreg->devreg, pad->dev_link);
}

static uint32_t pad_worker_run(uint32_t worker_id, void *arg)
{
    crosstalk2handy_pad_t *pad = (crosstalk2handy_pad_t *)arg;
    ldg_io_hid_t hid = LDG_STRUCT_ZERO_INIT;
    uint32_t res = 0;
    uint32_t ret = 0;
    uint8_t mode = (uint8_t)CROSSTALK2HANDY_PAD_MODE_TILT;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(worker_id >= (uint32_t)PAD_WORKERS)) { return LDG_ERR_FUNC_ARG_INVALID; }

    hid.handle = (uint64_t)LDG_IO_HID_HANDLE_NONE;

    res = pad_mode_get(pad, &mode);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_dev_open(pad, &hid); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return pad_end_set(pad, res); }

    if (mode == (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE) { ret = pad_stroke_loop_run(pad, &hid); }
    else
    {
        ret = pad_mode_set(pad, PAD_VAL_HDSP);
        if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = pad_pos_loop_run(pad, &hid, mode); }
    }

    res = pad_vibrate_off(pad, &hid);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = pad_dev_close(pad, &hid); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return pad_end_set(pad, res); }

    return pad_end_set(pad, ret);
}

uint32_t crosstalk2handy_pad_init(crosstalk2handy_pad_t *pad, crosstalk2handy_api_t *api, crosstalk2handy_devreg_t *devreg, crosstalk2handy_pad_log_cb_t log, void *mod)
{
    void *mem = 0x0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0 || api == 0x0 || devreg == 0x0 || log == 0x0 || mod == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = ldg_mem_zero(pad, (uint64_t)sizeof(crosstalk2handy_pad_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mem_alloc((uint64_t)PAD_DEV_CAP * (uint64_t)sizeof(crosstalk2handy_devreg_info_t), &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->dev_info = (crosstalk2handy_devreg_info_t *)mem;
    pad->devreg = devreg;
    pad->dev_link = (uint32_t)CROSSTALK2HANDY_DEVREG_LINK_NONE;
    pad->api = api;
    pad->log = log;
    pad->mod = mod;
    pad->velocity_cap = (uint32_t)PAD_CAP_NONE;

    res = ldg_mut_init(&pad->mut, LDG_TRUTH_FALSE);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->mut_ok = LDG_TRUTH_TRUE;

    res = ldg_cond_init(&pad->cond, LDG_TRUTH_FALSE);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->cond_ok = LDG_TRUTH_TRUE;

    res = ldg_mem_alloc((uint64_t)sizeof(ldg_thread_pool_t), &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mem_zero(mem, (uint64_t)sizeof(ldg_thread_pool_t));
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_thread_pool_init((ldg_thread_pool_t *)mem, (uint32_t)PAD_WORKERS); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK))
    {
        if (LDG_UNLIKELY(ldg_mem_dealloc(mem) != LDG_ERR_AOK)) { return LDG_ERR_MEM_BAD; }

        return res;
    }

    pad->pool = (ldg_thread_pool_t *)mem;

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_pad_stop(crosstalk2handy_pad_t *pad)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE || pad->cond_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->stopping = LDG_TRUTH_TRUE;
    ret = ldg_cond_bcast(&pad->cond);

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

uint32_t crosstalk2handy_pad_start(crosstalk2handy_pad_t *pad, uint8_t mode)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(mode != (uint8_t)CROSSTALK2HANDY_PAD_MODE_TILT && mode != (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE && mode != (uint8_t)CROSSTALK2HANDY_PAD_MODE_STICK)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE || pad->cond_ok != LDG_TRUTH_TRUE || pad->pool == 0x0)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (pad->status.running == LDG_TRUTH_TRUE || pad->sender_live == LDG_TRUTH_TRUE) { ret = LDG_ERR_EXISTS; }
    else
    {
        pad->status.running = LDG_TRUTH_TRUE;
        pad->status.mode = mode;
        pad->status.last_res = LDG_ERR_AOK;
        pad->stopping = LDG_TRUTH_FALSE;

        if (mode == (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE) { pad->sender_live = LDG_TRUTH_TRUE; }

        ret = ldg_mem_zero(&pad->stroke, (uint64_t)sizeof(pad->stroke));
        if (LDG_UNLIKELY(ret != LDG_ERR_AOK))
        {
            pad->status.running = LDG_TRUTH_FALSE;
            pad->sender_live = LDG_TRUTH_FALSE;
        }
    }

    res = ldg_mut_unlock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(ret != LDG_ERR_AOK)) { return ret; }

    ret = ldg_thread_pool_submit(pad->pool, pad_worker_run, pad);
    if (LDG_UNLIKELY(ret != LDG_ERR_AOK))
    {
        res = pad_end_set(pad, ret);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (mode != (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE) { return ret; }

        res = pad_sender_end_set(pad, ret);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        return ret;
    }

    if (mode != (uint8_t)CROSSTALK2HANDY_PAD_MODE_STROKE) { return LDG_ERR_AOK; }

    ret = ldg_thread_pool_submit(pad->pool, pad_sender_run, pad);
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { return LDG_ERR_AOK; }

    res = pad_sender_end_set(pad, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

uint32_t crosstalk2handy_pad_status_get(crosstalk2handy_pad_t *pad, crosstalk2handy_pad_status_t *out)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0 || out == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = ldg_mem_zero(out, (uint64_t)sizeof(crosstalk2handy_pad_status_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out = pad->status;

    return ldg_mut_unlock(&pad->mut);
}

uint32_t crosstalk2handy_pad_cap_set(crosstalk2handy_pad_t *pad, uint32_t cap)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(cap > (uint32_t)PAD_CAP_MAX)) { return LDG_ERR_RANGE; }

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->velocity_cap = cap;

    return ldg_mut_unlock(&pad->mut);
}

uint32_t crosstalk2handy_pad_cap_get(crosstalk2handy_pad_t *pad, uint32_t *out)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0 || out == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    *out = 0;

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out = pad->velocity_cap;

    return ldg_mut_unlock(&pad->mut);
}

uint32_t crosstalk2handy_pad_vibrate_set(crosstalk2handy_pad_t *pad, uint8_t lhs, uint8_t rhs)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(pad->mut_ok != LDG_TRUTH_TRUE)) { return LDG_ERR_NOT_INIT; }

    res = ldg_mut_lock(&pad->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pad->vibrate_lhs = lhs;
    pad->vibrate_rhs = rhs;
    pad->vibrate_dirty = LDG_TRUTH_TRUE;

    return ldg_mut_unlock(&pad->mut);
}

uint32_t crosstalk2handy_pad_shutdown(crosstalk2handy_pad_t *pad)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(pad == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (pad->mut_ok == LDG_TRUTH_TRUE && pad->cond_ok == LDG_TRUTH_TRUE)
    {
        res = crosstalk2handy_pad_stop(pad);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }
    }

    if (pad->pool != 0x0)
    {
        res = ldg_thread_pool_shutdown(pad->pool);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        res = ldg_mem_dealloc(pad->pool);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        pad->pool = 0x0;
    }

    if (pad->dev_info != 0x0)
    {
        res = ldg_mem_dealloc(pad->dev_info);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        pad->dev_info = 0x0;
    }

    if (pad->cond_ok == LDG_TRUTH_TRUE)
    {
        res = ldg_cond_destroy(&pad->cond);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        pad->cond_ok = LDG_TRUTH_FALSE;
    }

    if (pad->mut_ok != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    pad->mut_ok = LDG_TRUTH_FALSE;

    return ldg_mut_destroy(&pad->mut);
}
