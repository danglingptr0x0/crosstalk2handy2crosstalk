#include <stdint.h>

#include <dangling/core/err.h>
#include <dangling/core/macros.h>
#include <dangling/mem/alloc.h>
#include <dangling/mem/cpy.h>
#include <dangling/mem/region.h>
#include <dangling/mem/vmem.h>
#include <dangling/sys/info.h>
#include <dangling/sys/mod.h>
#include <dangling/sys/proc.h>

#include "devreg/devreg.h"

#define DEVREG_HOST_NAME "crosstalk.exe"
#define DEVREG_SYM_LIST "crosstalk_net_devreg_list"
#define DEVREG_SYM_OPEN "crosstalk_net_devreg_open"
#define DEVREG_SYM_CLOSE "crosstalk_net_devreg_close"
#define DEVREG_SYM_WR "crosstalk_net_devreg_wr"
#define DEVREG_SYM_RD "crosstalk_net_devreg_rd"
#define DEVREG_SYM_EXTENSION_REG "crosstalk_net_devreg_extension_reg"
#define DEVREG_SYM_EXTENSION_UNREG "crosstalk_net_devreg_extension_unreg"
#define DEVREG_BUFF_CAP (1024 * 1024)
#define DEVREG_TICK_SCAN_CAP (16 * 1024 * 1024)
#define DEVREG_STRIDE 8
#define DEVREG_HEAD_LEN 64
#define DEVREG_LOCAL_OFF 64
#define DEVREG_MUT_INIT_OFF 49
#define DEVREG_NET_OFF 56
#define DEVREG_ENTRY_LEN 456
#define DEVREG_ENTRY_OWNER_OFF 0
#define DEVREG_ENTRY_KIND_OFF 12
#define DEVREG_ENTRY_USER_OFF 432
#define DEVREG_ENTRY_LIVE_OFF 452
#define DEVREG_ADDR_NONE 0

static uint32_t devreg_sym_take(crosstalk2handy_devreg_t *devreg, const ldg_sys_mod_t *mod, const char *name, void *out_fn)
{
    uint64_t addr = 0;
    uint32_t res = 0;

    res = ldg_sys_mod_sym_get(&devreg->proc, mod, name, &addr);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return ldg_mem_cpy(out_fn, &addr, (uint64_t)sizeof(addr));
}

static uint32_t devreg_syms_resolve(crosstalk2handy_devreg_t *devreg)
{
    ldg_sys_mod_t mod = LDG_STRUCT_ZERO_INIT;
    uint32_t res = 0;

    res = ldg_sys_mod_find(&devreg->proc, DEVREG_HOST_NAME, &mod);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_LIST, &devreg->list);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_OPEN, &devreg->open);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_CLOSE, &devreg->close);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_WR, &devreg->wr);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_RD, &devreg->rd);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = devreg_sym_take(devreg, &mod, DEVREG_SYM_EXTENSION_REG, &devreg->extension_reg);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    return devreg_sym_take(devreg, &mod, DEVREG_SYM_EXTENSION_UNREG, &devreg->extension_unreg);
}

static uint8_t devreg_region_usable_is(const ldg_mem_region_t *region)
{
    if (region->committed != LDG_TRUTH_TRUE || region->readable != LDG_TRUTH_TRUE || region->writable != LDG_TRUTH_TRUE) { return LDG_TRUTH_FALSE; }

    if (region->guard == LDG_TRUTH_TRUE || region->kind != (uint8_t)LDG_MEM_REGION_KIND_PRIVATE) { return LDG_TRUTH_FALSE; }

    return LDG_TRUTH_TRUE;
}

static uint32_t devreg_head_ck(crosstalk2handy_devreg_t *devreg, uint64_t addr, uint8_t *out_match)
{
    uint8_t head[DEVREG_HEAD_LEN] = LDG_ARR_ZERO_INIT;
    uint64_t net = 0;
    uint64_t got = 0;
    uint32_t res = 0;

    *out_match = LDG_TRUTH_FALSE;

    res = ldg_mem_vmem_rd(&devreg->proc, addr, head, (uint64_t)sizeof(head), &got);
    if (res != LDG_ERR_AOK || got != (uint64_t)sizeof(head)) { return LDG_ERR_AOK; }

    res = ldg_mem_cpy(&net, &head[DEVREG_NET_OFF], (uint64_t)sizeof(net));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (head[DEVREG_MUT_INIT_OFF] == LDG_TRUTH_TRUE && net != (uint64_t)DEVREG_ADDR_NONE) { *out_match = LDG_TRUTH_TRUE; }

    return LDG_ERR_AOK;
}

static uint32_t devreg_entry_ck(const uint8_t *at, uint64_t addr, uint8_t *out_match)
{
    uint64_t user = 0;
    uint64_t owner = 0;
    uint32_t kind = 0;
    uint32_t res = 0;

    *out_match = LDG_TRUTH_FALSE;

    res = ldg_mem_cpy(&user, &at[DEVREG_ENTRY_USER_OFF], (uint64_t)sizeof(user));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (user != addr) { return LDG_ERR_AOK; }

    res = ldg_mem_cpy(&owner, &at[DEVREG_ENTRY_OWNER_OFF], (uint64_t)sizeof(owner));
    if (LDG_LIKELY(res == LDG_ERR_AOK)) { res = ldg_mem_cpy(&kind, &at[DEVREG_ENTRY_KIND_OFF], (uint64_t)sizeof(kind)); }

    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    if (owner != (uint64_t)CROSSTALK2HANDY_DEVREG_OWNER_LOCAL || kind > (uint32_t)CROSSTALK2HANDY_DEVREG_KIND_HID || at[DEVREG_ENTRY_LIVE_OFF] != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    *out_match = LDG_TRUTH_TRUE;

    return LDG_ERR_AOK;
}

static uint32_t devreg_chunk_scan(crosstalk2handy_devreg_t *devreg, uint64_t got)
{
    uint64_t at = 0;
    uint64_t addr = 0;
    uint32_t res = 0;
    uint8_t match = LDG_TRUTH_FALSE;

    for (at = 0; at + (uint64_t)DEVREG_ENTRY_LEN <= got; at = at + (uint64_t)DEVREG_STRIDE)
    {
        addr = devreg->chunk_addr + at;

        res = devreg_entry_ck(&devreg->buff[at], addr, &match);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (match != LDG_TRUTH_TRUE || addr < (uint64_t)DEVREG_LOCAL_OFF) { continue; }

        res = devreg_head_ck(devreg, addr - (uint64_t)DEVREG_LOCAL_OFF, &match);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (match != LDG_TRUTH_TRUE) { continue; }

        devreg->devreg = (void *)(uintptr_t)(addr - (uint64_t)DEVREG_LOCAL_OFF);
        devreg->found = LDG_TRUTH_TRUE;

        return LDG_ERR_AOK;
    }

    return LDG_ERR_AOK;
}

static uint32_t devreg_region_next(crosstalk2handy_devreg_t *devreg, uint8_t *out_wrapped)
{
    const ldg_mem_region_t *region = 0x0;
    uint64_t cunt = 0;
    uint32_t res = 0;

    *out_wrapped = LDG_TRUTH_FALSE;

    while (devreg->in_region != LDG_TRUTH_TRUE)
    {
        if (devreg->region_at >= devreg->region_cunt)
        {
            res = ldg_mem_region_list(&devreg->proc, devreg->scan_addr, devreg->region, (uint64_t)CROSSTALK2HANDY_DEVREG_REGION_CAP, &cunt);
            if (res != LDG_ERR_AOK || cunt == 0)
            {
                devreg->scan_addr = (uint64_t)DEVREG_ADDR_NONE;
                devreg->region_cunt = 0;
                devreg->region_at = 0;
                *out_wrapped = LDG_TRUTH_TRUE;

                return LDG_ERR_AOK;
            }

            if (cunt > (uint64_t)CROSSTALK2HANDY_DEVREG_REGION_CAP) { cunt = (uint64_t)CROSSTALK2HANDY_DEVREG_REGION_CAP; }

            devreg->region_cunt = (uint32_t)cunt;
            devreg->region_at = 0;
        }

        region = &devreg->region[devreg->region_at];
        devreg->region_at++;
        devreg->scan_addr = region->base + region->size;

        if (devreg_region_usable_is(region) != LDG_TRUTH_TRUE) { continue; }

        devreg->chunk_addr = region->base;
        devreg->region_end = region->base + region->size;
        devreg->in_region = LDG_TRUTH_TRUE;
    }

    return LDG_ERR_AOK;
}

static uint32_t devreg_scan_step(crosstalk2handy_devreg_t *devreg)
{
    uint64_t remaining = (uint64_t)DEVREG_TICK_SCAN_CAP;
    uint64_t want = 0;
    uint64_t got = 0;
    uint32_t res = 0;
    uint8_t wrapped = LDG_TRUTH_FALSE;

    while (remaining != 0 && devreg->found != LDG_TRUTH_TRUE)
    {
        res = devreg_region_next(devreg, &wrapped);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (wrapped == LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

        want = devreg->region_end - devreg->chunk_addr;
        if (want > (uint64_t)DEVREG_BUFF_CAP) { want = (uint64_t)DEVREG_BUFF_CAP; }

        got = 0;

        res = ldg_mem_vmem_rd(&devreg->proc, devreg->chunk_addr, devreg->buff, want, &got);
        if (res != LDG_ERR_AOK || got < (uint64_t)DEVREG_ENTRY_LEN)
        {
            devreg->in_region = LDG_TRUTH_FALSE;
            continue;
        }

        res = devreg_chunk_scan(devreg, got);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        if (devreg->chunk_addr + got >= devreg->region_end) { devreg->in_region = LDG_TRUTH_FALSE; }
        else { devreg->chunk_addr = devreg->chunk_addr + got - (uint64_t)DEVREG_ENTRY_LEN; }

        if (got >= remaining) { return LDG_ERR_AOK; }

        remaining = remaining - got;
    }

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_devreg_init(crosstalk2handy_devreg_t *devreg)
{
    void *mem = 0x0;
    uint64_t pid = 0;
    uint32_t res = 0;

    if (LDG_UNLIKELY(devreg == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    res = ldg_mem_zero(devreg, (uint64_t)sizeof(crosstalk2handy_devreg_t));
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_mem_alloc((uint64_t)DEVREG_BUFF_CAP, &mem);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    devreg->buff = (uint8_t *)mem;

    res = ldg_sys_pid_get(&pid);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    res = ldg_sys_proc_open((uint32_t)pid, &devreg->proc);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    devreg->proc_ok = LDG_TRUTH_TRUE;

    res = devreg_syms_resolve(devreg);
    if (res != LDG_ERR_AOK) { return res; }

    devreg->resolved = LDG_TRUTH_TRUE;

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_devreg_tick(crosstalk2handy_devreg_t *devreg, uint8_t *out_found)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(devreg == 0x0 || out_found == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    *out_found = devreg->found;

    if (devreg->resolved != LDG_TRUTH_TRUE || devreg->found == LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    res = devreg_scan_step(devreg);
    if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

    *out_found = devreg->found;

    return LDG_ERR_AOK;
}

uint32_t crosstalk2handy_devreg_shutdown(crosstalk2handy_devreg_t *devreg)
{
    uint32_t res = 0;

    if (LDG_UNLIKELY(devreg == 0x0)) { return LDG_ERR_FUNC_ARG_NULL; }

    devreg->found = LDG_TRUTH_FALSE;
    devreg->devreg = 0x0;

    if (devreg->buff != 0x0)
    {
        res = ldg_mem_dealloc(devreg->buff);
        if (LDG_UNLIKELY(res != LDG_ERR_AOK)) { return res; }

        devreg->buff = 0x0;
    }

    if (devreg->proc_ok != LDG_TRUTH_TRUE) { return LDG_ERR_AOK; }

    devreg->proc_ok = LDG_TRUTH_FALSE;

    return ldg_sys_proc_close(&devreg->proc);
}
