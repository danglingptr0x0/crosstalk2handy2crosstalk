#ifndef CROSSTALK2HANDY_PAD_H
#define CROSSTALK2HANDY_PAD_H

#include <stdint.h>

#include <dangling/thread/pool.h>
#include <dangling/thread/sync.h>

#include "api/api.h"
#include "devreg/devreg.h"

#define CROSSTALK2HANDY_PAD_RESP_CAP 96
#define CROSSTALK2HANDY_PAD_MODE_TILT 0
#define CROSSTALK2HANDY_PAD_MODE_STROKE 1
#define CROSSTALK2HANDY_PAD_MODE_STICK 2

typedef uint32_t (*crosstalk2handy_pad_log_cb_t)(void *mod, const char *fmt, ...);

typedef struct crosstalk2handy_pad_status
{
    uint64_t reports;
    uint64_t sends;
    uint32_t pos;
    uint32_t last_res;
    uint8_t running;
    uint8_t mode;
    uint8_t pudding[6];
    char resp[CROSSTALK2HANDY_PAD_RESP_CAP];
} crosstalk2handy_pad_status_t;

typedef struct crosstalk2handy_pad_stroke
{
    uint32_t velocity;
    uint32_t slide_min;
    uint32_t slide_max;
    uint32_t freq;
    uint32_t len;
    uint8_t run;
    uint8_t pudding[3];
} crosstalk2handy_pad_stroke_t;

typedef struct crosstalk2handy_pad
{
    ldg_mut_t mut;
    ldg_cond_t cond;
    ldg_thread_pool_t *pool;
    crosstalk2handy_api_t *api;
    crosstalk2handy_devreg_t *devreg;
    crosstalk2handy_devreg_info_t *dev_info;
    crosstalk2handy_pad_log_cb_t log;
    void *mod;
    crosstalk2handy_pad_status_t status;
    crosstalk2handy_pad_stroke_t stroke;
    double pos;
    uint8_t mut_ok;
    uint8_t cond_ok;
    uint8_t stopping;
    uint8_t sender_live;
    uint32_t velocity_cap;
    uint32_t dev_link;
    uint8_t vibrate_lhs;
    uint8_t vibrate_rhs;
    uint8_t vibrate_dirty;
    uint8_t dev_on;
    uint64_t vibrate_at;
} crosstalk2handy_pad_t;

uint32_t crosstalk2handy_pad_init(crosstalk2handy_pad_t *pad, crosstalk2handy_api_t *api, crosstalk2handy_devreg_t *devreg, crosstalk2handy_pad_log_cb_t log, void *mod);
uint32_t crosstalk2handy_pad_shutdown(crosstalk2handy_pad_t *pad);
uint32_t crosstalk2handy_pad_start(crosstalk2handy_pad_t *pad, uint8_t mode);
uint32_t crosstalk2handy_pad_stop(crosstalk2handy_pad_t *pad);
uint32_t crosstalk2handy_pad_status_get(crosstalk2handy_pad_t *pad, crosstalk2handy_pad_status_t *out);
uint32_t crosstalk2handy_pad_cap_set(crosstalk2handy_pad_t *pad, uint32_t cap);
uint32_t crosstalk2handy_pad_cap_get(crosstalk2handy_pad_t *pad, uint32_t *out);
uint32_t crosstalk2handy_pad_vibrate_set(crosstalk2handy_pad_t *pad, uint8_t lhs, uint8_t rhs);

#endif
