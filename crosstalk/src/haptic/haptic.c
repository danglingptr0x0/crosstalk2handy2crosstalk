#include <stdint.h>

#include <dangling/arch/amd64/atomic.h>
#include <dangling/audio/audio.h>
#include <dangling/core/bits.h>
#include <dangling/core/err.h>
#include <dangling/core/macros.h>
#include <dangling/io/file.h>
#include <dangling/mem/alloc.h>
#include <dangling/math/math.h>
#include <dangling/mem/cpy.h>
#include <dangling/str/str.h>
#include <dangling/thread/sync.h>
#include <dangling/time/time.h>

#include "haptic/haptic.h"

#define HAPTIC_RATE 48000
#define HAPTIC_CHANNELS 4
#define HAPTIC_STEREO 2
#define HAPTIC_DEPTH 16
#define HAPTIC_SAMPLE_BYTES 2
#define HAPTIC_SAMPLE_LOW_AT 0
#define HAPTIC_SAMPLE_HIGH_AT 1
#define HAPTIC_FRAME_BYTES 8
#define HAPTIC_SPKR_FRAME_BYTES 4
#define HAPTIC_LHS_CHANNEL 2
#define HAPTIC_RHS_CHANNEL 3
#define HAPTIC_SPKR_LHS_CHANNEL 0
#define HAPTIC_SPKR_RHS_CHANNEL 1
#define HAPTIC_DEV_CAP 32
#define HAPTIC_NAME "DualSense"
#define HAPTIC_SAMPLE_PEAK 32767.0
#define HAPTIC_SAMPLE_SPAN 65536.0
#define HAPTIC_LEVEL_TOP 255.0
#define HAPTIC_FREQ_MIN 1
#define HAPTIC_FREQ_MAX 1000
#define HAPTIC_LEVEL_OFF 0

#define HAPTIC_LOG_ENGAGE_FMT "haptic: engage; dev: %u32; err: %u32"
#define HAPTIC_LOG_RELEASE_FMT "haptic: release; err: %u32"
#define HAPTIC_LOG_SPKR_ENGAGE_FMT "haptic: speaker engage; dev: %u32; err: %u32"
#define HAPTIC_LOG_SPKR_RELEASE_FMT "haptic: speaker release; err: %u32"
#define HAPTIC_LOG_PULL_FMT "haptic: pulls: %u64; frames: %u64; lhs: %u32; rhs: %u32; freq: %u32"
#define HAPTIC_PULL_LOG_INTERVAL 1000
#define HAPTIC_CLIP_CAP (64 * LDG_MIB)
#define HAPTIC_IO_ALIGN 4096
#define HAPTIC_IO_ALIGN_MASK 4095
#define HAPTIC_ACCESS_NONE 0
#define HAPTIC_CLIP_CHANNELS_MAX 2
#define HAPTIC_CLIP_RHS_SRC 1
#define HAPTIC_SIGN_MIN 32768.0
#define HAPTIC_LOG_CLIP_FMT "haptic: clip; path: %.191s; frames: %u64; rate: %u32; channels: %u32; err: %u32"

static uint32_t haptic_dev_find(crosstalk2handy_haptic_t *haptic, uint32_t *out)
{
    uint64_t at = 0;
    uint32_t cunt = 0;
    uint32_t idx = 0;
    uint32_t res = 0;

    *out = 0;

    res = ldg_audio_dev_list(haptic->dev_infos, (uint32_t)HAPTIC_DEV_CAP, &cunt);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (cunt > (uint32_t)HAPTIC_DEV_CAP) { cunt = (uint32_t)HAPTIC_DEV_CAP; }

    res = LDG_ERR_NOT_FOUND;

    for (idx = 0; idx < cunt && res != LDG_ERR_AOK; idx++)
    {
        if (ldg_str_substring_find(haptic->dev_infos[idx].name, HAPTIC_NAME, (uint64_t)LDG_AUDIO_NAME_MAX, &at) != LDG_ERR_AOK) { continue; }

        *out = haptic->dev_infos[idx].id;
        res = LDG_ERR_AOK;
    }

    return res;
}

static uint32_t haptic_sample_put(uint8_t *at, double val)
{
    uint32_t word = 0;

    if (val < 0) { val = HAPTIC_SAMPLE_SPAN + val; }

    word = (uint32_t)val;
    at[HAPTIC_SAMPLE_LOW_AT] = (uint8_t)(word & (uint32_t)LDG_BYTE_MASK);
    at[HAPTIC_SAMPLE_HIGH_AT] = (uint8_t)((word >> LDG_BYTE_BITS) & (uint32_t)LDG_BYTE_MASK);

    return LDG_ERR_AOK;
}

static uint32_t haptic_wave_mix(crosstalk2handy_haptic_t *haptic, uint8_t *out, uint32_t frame_cunt, uint32_t rate, double freq, double lhs, double rhs)
{
    double step = LDG_MATH_TAU * freq / (double)rate;
    double wave = 0;
    uint32_t frame = 0;
    uint32_t res = LDG_ERR_AOK;
    uint8_t *at = 0x0;

    for (frame = 0; frame < frame_cunt && res == LDG_ERR_AOK; frame++)
    {
        wave = ldg_math_sin_get(haptic->phase);
        haptic->phase = haptic->phase + step;

        if (haptic->phase >= LDG_MATH_TAU) { haptic->phase = haptic->phase - LDG_MATH_TAU; }

        at = &out[(uint64_t)frame * (uint64_t)HAPTIC_FRAME_BYTES];

        res = haptic_sample_put(&at[(uint64_t)HAPTIC_LHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], wave * lhs / HAPTIC_LEVEL_TOP * HAPTIC_SAMPLE_PEAK);
        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_sample_put(&at[(uint64_t)HAPTIC_RHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], wave * rhs / HAPTIC_LEVEL_TOP * HAPTIC_SAMPLE_PEAK); }
    }

    return res;
}

static uint32_t haptic_sample_get(const uint8_t *at, double *out)
{
    double val = (double)((uint32_t)at[HAPTIC_SAMPLE_LOW_AT] | ((uint32_t)at[HAPTIC_SAMPLE_HIGH_AT] << LDG_BYTE_BITS));

    *out = 0;

    if (val >= HAPTIC_SIGN_MIN) { val = val - HAPTIC_SAMPLE_SPAN; }

    *out = val;

    return LDG_ERR_AOK;
}

static uint32_t haptic_clip_next(const crosstalk2handy_haptic_t *haptic, double *pos, double step, double *out_lhs, double *out_rhs)
{
    const uint8_t *src = 0x0;
    uint64_t idx = (uint64_t)*pos;
    uint32_t res = 0;

    *out_lhs = 0;
    *out_rhs = 0;

    if (idx >= haptic->clip_frames)
    {
        *pos = 0;
        idx = 0;
    }

    src = &haptic->clip_pcm[idx * (uint64_t)haptic->clip_channels * (uint64_t)HAPTIC_SAMPLE_BYTES];

    res = haptic_sample_get(src, out_lhs);
    *out_rhs = *out_lhs;

    if (res == LDG_ERR_AOK && haptic->clip_channels == (uint16_t)HAPTIC_CLIP_CHANNELS_MAX) { res = haptic_sample_get(&src[(uint64_t)HAPTIC_CLIP_RHS_SRC * (uint64_t)HAPTIC_SAMPLE_BYTES], out_rhs); }

    *pos = *pos + step;

    if (*pos >= (double)haptic->clip_frames) { *pos = *pos - (double)haptic->clip_frames; }

    return res;
}

static uint32_t haptic_clip_mix(crosstalk2handy_haptic_t *haptic, uint8_t *out, uint32_t frame_cunt, uint32_t rate, double lhs, double rhs)
{
    double step = (double)haptic->clip_rate / (double)rate;
    double sample_lhs = 0;
    double sample_rhs = 0;
    uint32_t frame = 0;
    uint32_t res = LDG_ERR_AOK;
    uint8_t *at = 0x0;

    for (frame = 0; frame < frame_cunt && res == LDG_ERR_AOK; frame++)
    {
        res = haptic_clip_next(haptic, &haptic->clip_pos, step, &sample_lhs, &sample_rhs);

        at = &out[(uint64_t)frame * (uint64_t)HAPTIC_FRAME_BYTES];

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_sample_put(&at[(uint64_t)HAPTIC_LHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], sample_lhs * lhs / HAPTIC_LEVEL_TOP); }

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_sample_put(&at[(uint64_t)HAPTIC_RHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], sample_rhs * rhs / HAPTIC_LEVEL_TOP); }
    }

    return res;
}

static uint32_t haptic_spkr_mix(crosstalk2handy_haptic_t *haptic, uint8_t *out, uint32_t frame_cunt)
{
    double step = (double)haptic->clip_rate / (double)HAPTIC_RATE;
    double sample_lhs = 0;
    double sample_rhs = 0;
    uint32_t frame = 0;
    uint32_t res = LDG_ERR_AOK;
    uint8_t *at = 0x0;

    for (frame = 0; frame < frame_cunt && res == LDG_ERR_AOK; frame++)
    {
        res = haptic_clip_next(haptic, &haptic->spkr_pos, step, &sample_lhs, &sample_rhs);

        at = &out[(uint64_t)frame * (uint64_t)HAPTIC_SPKR_FRAME_BYTES];

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_sample_put(&at[(uint64_t)HAPTIC_SPKR_LHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], sample_lhs); }

        if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_sample_put(&at[(uint64_t)HAPTIC_SPKR_RHS_CHANNEL * (uint64_t)HAPTIC_SAMPLE_BYTES], sample_rhs); }
    }

    return res;
}

static uint32_t haptic_actuator_mix(crosstalk2handy_haptic_t *haptic, uint8_t *out, uint32_t frame_cunt, uint32_t rate, double freq, double lhs, double rhs)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (haptic->clip_on == LDG_TRUTH_TRUE && haptic->clip_frames != 0) { ret = haptic_clip_mix(haptic, out, frame_cunt, rate, lhs, rhs); }
    else { ret = haptic_wave_mix(haptic, out, frame_cunt, rate, freq, lhs, rhs); }

    res = ldg_mut_unlock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t haptic_pull_cb(void *user, void *buff, uint32_t frame_cunt, uint32_t *out_cunt)
{
    crosstalk2handy_haptic_t *haptic = (crosstalk2handy_haptic_t *)user;
    double freq = 0;
    double lhs = 0;
    double rhs = 0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(haptic == 0x0 || buff == 0x0 || out_cunt == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    *out_cunt = 0;

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    freq = haptic->freq;
    lhs = haptic->lhs;
    rhs = haptic->rhs;
    haptic->pulls++;
    haptic->pull_frames = haptic->pull_frames + (uint64_t)frame_cunt;

    res = ldg_mut_unlock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mem_zero(buff, (uint64_t)frame_cunt * (uint64_t)HAPTIC_FRAME_BYTES);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_actuator_mix(haptic, (uint8_t *)buff, frame_cunt, (uint32_t)HAPTIC_RATE, freq, lhs, rhs); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out_cunt = frame_cunt;

    return LDG_ERR_AOK;
}

static uint32_t haptic_spkr_cb(void *user, void *buff, uint32_t frame_cunt, uint32_t *out_cunt)
{
    crosstalk2handy_haptic_t *haptic = (crosstalk2handy_haptic_t *)user;
    uint32_t res = 0;
    uint32_t ret = LDG_ERR_AOK;

    if (LDG_UNLIKELY(haptic == 0x0 || buff == 0x0 || out_cunt == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    *out_cunt = 0;

    res = ldg_mem_zero(buff, (uint64_t)frame_cunt * (uint64_t)HAPTIC_SPKR_FRAME_BYTES);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (haptic->clip_on == LDG_TRUTH_TRUE && haptic->clip_frames != 0) { ret = haptic_spkr_mix(haptic, (uint8_t *)buff, frame_cunt); }

    res = ldg_mut_unlock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(ret != LDG_ERR_AOK)) { return ret; }

    *out_cunt = frame_cunt;

    return LDG_ERR_AOK;
}

static uint32_t haptic_dev_shut(ldg_audio_dev_t *dev)
{
    uint32_t res = 0;

    if (dev->open != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    res = ldg_audio_sink_pcm_close(dev);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ldg_audio_dev_close(dev);
}

static uint32_t haptic_dev_start(ldg_audio_dev_t *dev, uint32_t id, uint16_t channels, ldg_audio_pcm_pull_cb_t cb, void *user)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    res = ldg_audio_dev_open(id, dev);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = ldg_audio_sink_pcm_open(dev, (uint32_t)HAPTIC_RATE, channels, (uint16_t)HAPTIC_DEPTH);
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = ldg_audio_sink_pcm_src_set(dev, cb, user); }

    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { return LDG_ERR_AOK; }

    res = haptic_dev_shut(dev);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t haptic_spkr_release(crosstalk2handy_haptic_t *haptic)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (haptic->spkr_on != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    haptic->spkr_on = LDG_TRUTH_FALSE;

    ret = haptic_dev_shut(&haptic->spkr);

    res = haptic->log(haptic->mod, HAPTIC_LOG_SPKR_RELEASE_FMT, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t haptic_spkr_engage(crosstalk2handy_haptic_t *haptic)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (haptic->spkr_on == LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    ret = haptic_dev_start(&haptic->spkr, (uint32_t)LDG_AUDIO_DEV_ID_DEFAULT, (uint16_t)HAPTIC_STEREO, haptic_spkr_cb, haptic);
    if (ret == LDG_ERR_AOK) { haptic->spkr_on = LDG_TRUTH_TRUE; }

    res = haptic->log(haptic->mod, HAPTIC_LOG_SPKR_ENGAGE_FMT, haptic->spkr.id, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t haptic_release(crosstalk2handy_haptic_t *haptic)
{
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_LD_ACQUIRE(haptic->engaged) != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    LDG_ST_RELEASE(haptic->engaged, LDG_TRUTH_FALSE);

    ret = haptic_dev_shut(&haptic->dev);

    res = haptic->log(haptic->mod, HAPTIC_LOG_RELEASE_FMT, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

static uint32_t haptic_engage(crosstalk2handy_haptic_t *haptic)
{
    uint32_t id = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_LD_ACQUIRE(haptic->engaged) == LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    ret = haptic_dev_find(haptic, &id);
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = haptic_dev_start(&haptic->dev, id, (uint16_t)HAPTIC_CHANNELS, haptic_pull_cb, haptic); }

    if (ret == LDG_ERR_AOK) { LDG_ST_RELEASE(haptic->engaged, LDG_TRUTH_TRUE); }

    res = haptic->log(haptic->mod, HAPTIC_LOG_ENGAGE_FMT, id, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ret;
}

uint32_t crosstalk2handy_haptic_init(crosstalk2handy_haptic_t *haptic, crosstalk2handy_haptic_log_cb_t log, void *mod)
{
    void *mem = 0x0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(haptic == 0x0 || log == 0x0 || mod == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = ldg_mem_zero(haptic, (uint64_t)sizeof(crosstalk2handy_haptic_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->log = log;
    haptic->mod = mod;

    res = ldg_mut_init(&haptic->mut, LDG_TRUTH_FALSE);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->mut_ok = LDG_TRUTH_TRUE;

    res = ldg_mem_alloc((uint64_t)HAPTIC_DEV_CAP * (uint64_t)sizeof(ldg_audio_dev_info_t), &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->dev_infos = (ldg_audio_dev_info_t *)mem;

    res = ldg_mem_alloc((uint64_t)HAPTIC_CLIP_CAP + (uint64_t)HAPTIC_IO_ALIGN, &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->clip_mem = (uint8_t *)mem;
    haptic->clip_raw = (uint8_t *)(((uintptr_t)mem + (uintptr_t)HAPTIC_IO_ALIGN_MASK) & ~(uintptr_t)HAPTIC_IO_ALIGN_MASK);

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_haptic_set(crosstalk2handy_haptic_t *haptic, uint32_t freq, uint8_t lhs, uint8_t rhs)
{
    uint32_t res = 0;
    uint8_t off = LDG_TRUTH_FALSE;

    if (LDG_UNLIKELY(haptic == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(haptic->mut_ok != LDG_TRUTH_TRUE || haptic->dev_infos == 0x0)) { return LDG_ERR_NOT_INIT; }

    off = lhs == (uint8_t)HAPTIC_LEVEL_OFF && rhs == (uint8_t)HAPTIC_LEVEL_OFF ? LDG_TRUTH_TRUE : LDG_TRUTH_FALSE;

    if (LDG_UNLIKELY(off != LDG_TRUTH_TRUE && (freq < (uint32_t)HAPTIC_FREQ_MIN || freq > (uint32_t)HAPTIC_FREQ_MAX))) { return LDG_ERR_RANGE; }

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->freq = (double)freq;
    haptic->lhs = (double)lhs;
    haptic->rhs = (double)rhs;
    haptic->clip_on = LDG_TRUTH_FALSE;

    res = ldg_mut_unlock(&haptic->mut);
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = haptic_spkr_release(haptic); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (off == LDG_TRUTH_TRUE) { return haptic_release(haptic); }

    return haptic_engage(haptic);
}

static uint32_t haptic_pull_log(crosstalk2handy_haptic_t *haptic)
{
    uint64_t stamp = 0;
    uint64_t now = 0;
    uint64_t pulls = 0;
    uint64_t frames = 0;
    uint32_t lhs = 0;
    uint32_t rhs = 0;
    uint32_t freq = 0;
    uint32_t res = 0;

    res = ldg_time_monotonic_ns_get(&stamp);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    now = stamp / (uint64_t)LDG_NS_PER_MS;

    if (now - haptic->logged_at < (uint64_t)HAPTIC_PULL_LOG_INTERVAL) { return LDG_ERR_AOK; }

    haptic->logged_at = now;

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    pulls = haptic->pulls;
    frames = haptic->pull_frames;
    lhs = (uint32_t)haptic->lhs;
    rhs = (uint32_t)haptic->rhs;
    freq = (uint32_t)haptic->freq;

    res = ldg_mut_unlock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return haptic->log(haptic->mod, HAPTIC_LOG_PULL_FMT, pulls, frames, lhs, rhs, freq);
}

uint32_t crosstalk2handy_haptic_tick(crosstalk2handy_haptic_t *haptic)
{
    if (LDG_UNLIKELY(haptic == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_LD_ACQUIRE(haptic->engaged) != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    return haptic_pull_log(haptic);
}

static uint32_t haptic_file_rd(const char *path, uint8_t *dst, uint64_t cap, uint64_t *out_len)
{
    ldg_io_file_t *file = 0x0;
    uint64_t total = 0;
    uint64_t want = 0;
    uint64_t got = 0;
    uint32_t res = 0;
    uint32_t ret = LDG_ERR_AOK;

    *out_len = 0;

    res = ldg_io_file_open(path, (uint32_t)(LDG_IO_RD_ONLY | LDG_IO_DIRECT), (uint32_t)HAPTIC_ACCESS_NONE, &file);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    while (total < cap)
    {
        want = cap - total;
        got = 0;

        ret = ldg_io_file_rd(file, &dst[total], want, &got);
        if (ret == LDG_ERR_EOF)
        {
            ret = LDG_ERR_AOK;
            break;
        }

        if (LDG_UNLIKELY(ret != LDG_ERR_AOK) || got == 0) { break; }

        total = total + got;

        if (got < want) { break; }
    }

    res = ldg_io_file_close(file);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out_len = total;

    return ret;
}

static uint32_t haptic_clip_take(crosstalk2handy_haptic_t *haptic, uint64_t len, uint8_t lhs, uint8_t rhs, ldg_audio_wav_info_t *out_wav)
{
    uint32_t res = 0;

    res = ldg_mem_zero(out_wav, (uint64_t)sizeof(ldg_audio_wav_info_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_audio_wav_unwrap(haptic->clip_raw, len, out_wav);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(out_wav->bit_depth != (uint16_t)HAPTIC_DEPTH || out_wav->channel_cunt == 0 || out_wav->channel_cunt > (uint16_t)HAPTIC_CLIP_CHANNELS_MAX || out_wav->frame_cunt == 0 || out_wav->rate == 0)) { return LDG_ERR_UNSUPPORTED; }

    if (LDG_UNLIKELY(out_wav->data_off > len || out_wav->frame_cunt * (uint64_t)out_wav->channel_cunt * (uint64_t)HAPTIC_SAMPLE_BYTES > len - out_wav->data_off)) { return LDG_ERR_BOUNDS; }

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->clip_pcm = &haptic->clip_raw[out_wav->data_off];
    haptic->clip_frames = out_wav->frame_cunt;
    haptic->clip_rate = out_wav->rate;
    haptic->clip_channels = out_wav->channel_cunt;
    haptic->clip_pos = 0;
    haptic->spkr_pos = 0;
    haptic->lhs = (double)lhs;
    haptic->rhs = (double)rhs;
    haptic->clip_on = LDG_TRUTH_TRUE;

    return ldg_mut_unlock(&haptic->mut);
}

static uint32_t haptic_clip_hold(crosstalk2handy_haptic_t *haptic)
{
    uint32_t res = 0;

    res = ldg_mut_lock(&haptic->mut);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    haptic->clip_on = LDG_TRUTH_FALSE;

    return ldg_mut_unlock(&haptic->mut);
}

uint32_t crosstalk2handy_haptic_clip_play(crosstalk2handy_haptic_t *haptic, const char *path, uint8_t lhs, uint8_t rhs)
{
    ldg_io_info_t info = LDG_STRUCT_ZERO_INIT;
    ldg_audio_wav_info_t wav = LDG_STRUCT_ZERO_INIT;
    uint64_t len = 0;
    uint32_t res = 0;
    uint32_t ret = 0;

    if (LDG_UNLIKELY(haptic == 0x0 || path == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    if (LDG_UNLIKELY(haptic->mut_ok != LDG_TRUTH_TRUE || haptic->clip_raw == 0x0)) { return LDG_ERR_NOT_INIT; }

    res = ldg_io_path_info_get(path, &info);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(info.is_file != LDG_TRUTH_TRUE)) { return LDG_ERR_FUNC_ARG_INVALID; }

    if (LDG_UNLIKELY(info.size > (uint64_t)HAPTIC_CLIP_CAP)) { return LDG_ERR_FULL; }

    res = haptic_clip_hold(haptic);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    ret = haptic_file_rd(path, haptic->clip_raw, (uint64_t)HAPTIC_CLIP_CAP, &len);
    if (LDG_LIKELY(ret == LDG_ERR_AOK)) { ret = haptic_clip_take(haptic, len, lhs, rhs, &wav); }

    res = haptic->log(haptic->mod, HAPTIC_LOG_CLIP_FMT, path, wav.frame_cunt, wav.rate, (uint32_t)wav.channel_cunt, ret);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (LDG_UNLIKELY(ret != LDG_ERR_AOK)) { return ret; }

    res = haptic_engage(haptic);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return haptic_spkr_engage(haptic);
}

uint32_t crosstalk2handy_haptic_shutdown(crosstalk2handy_haptic_t *haptic)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(haptic == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = haptic_spkr_release(haptic);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = haptic_release(haptic);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (haptic->dev_infos != 0x0)
    {
        res = ldg_mem_dealloc(haptic->dev_infos);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        haptic->dev_infos = 0x0;
    }

    if (haptic->clip_mem != 0x0)
    {
        res = ldg_mem_dealloc(haptic->clip_mem);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        haptic->clip_mem = 0x0;
        haptic->clip_raw = 0x0;
    }

    if (haptic->mut_ok != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    haptic->mut_ok = LDG_TRUTH_FALSE;

    return ldg_mut_destroy(&haptic->mut);
}
