#ifndef CROSSTALK2HANDY_HDY_H
#define CROSSTALK2HANDY_HDY_H

#include <stdint.h>

#include "api/api.h"
#include "devreg/devreg.h"
#include "haptic/haptic.h"
#include "pad/pad.h"

#define CROSSTALK2HANDY_HDY_CMD_NAME "hdy"
#define CROSSTALK2HANDY_HDY_CMD_DESC "Handy REST API v2"
#define CROSSTALK2HANDY_HDY_CMD_WORDS "tok pad mode connected info settings status hamp hdsp hssp hstp maintenance ota slide servertime help"

typedef struct crosstalk2handy_hdy_ctx
{
    crosstalk2handy_api_t api;
    crosstalk2handy_pad_t pad;
    crosstalk2handy_haptic_t haptic;
    crosstalk2handy_devreg_t devreg;
    const void *host;
    void *mod;
    uint8_t devreg_found;
    uint8_t pudding[7];
} crosstalk2handy_hdy_ctx_t;

uint32_t crosstalk2handy_hdy_init(const void *host, void *mod);

#endif
