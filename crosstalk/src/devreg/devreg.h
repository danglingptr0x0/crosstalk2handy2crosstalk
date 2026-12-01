#ifndef CROSSTALK2HANDY_DEVREG_H
#define CROSSTALK2HANDY_DEVREG_H

#include <stdint.h>

#include <dangling/mem/region.h>
#include <dangling/sys/proc.h>

#define CROSSTALK2HANDY_DEVREG_NAME_CAP 64
#define CROSSTALK2HANDY_DEVREG_PATH_CAP 256
#define CROSSTALK2HANDY_DEVREG_REGION_CAP 512
#define CROSSTALK2HANDY_DEVREG_OWNER_LOCAL 0
#define CROSSTALK2HANDY_DEVREG_LINK_NONE UINT32_MAX
#define CROSSTALK2HANDY_DEVREG_KIND_SERIAL 0
#define CROSSTALK2HANDY_DEVREG_KIND_HID 1
#define CROSSTALK2HANDY_DEVREG_KIND_EXTENSION 2
#define CROSSTALK2HANDY_DEVREG_CONTROL_EXTENSION_FIRST 256

typedef struct crosstalk2handy_devreg_info
{
    uint64_t owner;
    uint32_t id;
    uint32_t kind;
    uint16_t vid;
    uint16_t pid;
    uint16_t usage_page;
    uint16_t usage;
    char name[CROSSTALK2HANDY_DEVREG_NAME_CAP];
    char path[CROSSTALK2HANDY_DEVREG_PATH_CAP];
} crosstalk2handy_devreg_info_t;

typedef struct crosstalk2handy_devreg_ops
{
    uint32_t (*open)(void *user, void **out_handle);
    uint32_t (*close)(void *user, void *handle);
    uint32_t (*wr)(void *user, void *handle, const uint8_t *buff, uint64_t len, uint64_t *out_sent);
    uint32_t (*rd)(void *user, void *handle, uint8_t *buff, uint64_t cap, uint64_t *out_got);
    uint32_t (*control)(void *user, void *handle, uint32_t op, const uint8_t *in, uint64_t in_len, uint8_t *out, uint64_t cap, uint64_t *out_len);
} crosstalk2handy_devreg_ops_t;

typedef uint32_t (*crosstalk2handy_devreg_list_cb_t)(void *devreg, crosstalk2handy_devreg_info_t *out, uint32_t cap, uint32_t *out_cunt);
typedef uint32_t (*crosstalk2handy_devreg_open_cb_t)(void *devreg, uint64_t owner, uint32_t id, uint32_t *out_link);
typedef uint32_t (*crosstalk2handy_devreg_close_cb_t)(void *devreg, uint32_t link);
typedef uint32_t (*crosstalk2handy_devreg_wr_cb_t)(void *devreg, uint32_t link, const uint8_t *buff, uint64_t len, uint64_t *out_sent);
typedef uint32_t (*crosstalk2handy_devreg_rd_cb_t)(void *devreg, uint32_t link, uint8_t *buff, uint64_t cap, uint64_t *out_got);
typedef uint32_t (*crosstalk2handy_devreg_extension_reg_cb_t)(void *devreg, const char *name, const crosstalk2handy_devreg_ops_t *ops, void *user, uint32_t *out_id);
typedef uint32_t (*crosstalk2handy_devreg_extension_unreg_cb_t)(void *devreg, uint32_t id);

typedef struct crosstalk2handy_devreg
{
    ldg_sys_proc_t proc;
    ldg_mem_region_t region[CROSSTALK2HANDY_DEVREG_REGION_CAP];
    uint8_t *buff;
    void *devreg;
    crosstalk2handy_devreg_list_cb_t list;
    crosstalk2handy_devreg_open_cb_t open;
    crosstalk2handy_devreg_close_cb_t close;
    crosstalk2handy_devreg_wr_cb_t wr;
    crosstalk2handy_devreg_rd_cb_t rd;
    crosstalk2handy_devreg_extension_reg_cb_t extension_reg;
    crosstalk2handy_devreg_extension_unreg_cb_t extension_unreg;
    uint64_t scan_addr;
    uint64_t chunk_addr;
    uint64_t region_end;
    uint32_t region_cunt;
    uint32_t region_at;
    uint8_t proc_ok;
    uint8_t resolved;
    uint8_t found;
    uint8_t in_region;
    uint8_t pudding[4];
} crosstalk2handy_devreg_t;

uint32_t crosstalk2handy_devreg_init(crosstalk2handy_devreg_t *devreg);
uint32_t crosstalk2handy_devreg_shutdown(crosstalk2handy_devreg_t *devreg);
uint32_t crosstalk2handy_devreg_tick(crosstalk2handy_devreg_t *devreg, uint8_t *out_found);

#endif
