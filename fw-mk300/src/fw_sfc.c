#include "fw_sfc.h"

#include "fw_hal.h"

static FwSfcBusOps g_bus;
static FwSfcStats g_stats;
static bool g_ready;

void fw_sfc_init(void) {
    g_ready = false;
    g_bus.ctx = (void *)0;
    g_bus.mmio_base = 0U;
    g_bus.read_bytes = (bool (*)(void *, uint32_t, uint8_t *, uint32_t))0;
    g_bus.page_program = (bool (*)(void *, uint32_t, const uint8_t *, uint32_t))0;
    g_bus.erase_cmd = (bool (*)(void *, uint8_t, uint32_t))0;

    g_stats.reads = 0U;
    g_stats.pages_programmed = 0U;
    g_stats.page_erases_0x81 = 0U;
    g_stats.sector_erases_0x20 = 0U;
    g_stats.rejected_ops = 0U;
}

void fw_sfc_register_bus(const FwSfcBusOps *ops) {
    fw_sfc_init();
    if (ops == (const FwSfcBusOps *)0 || ops->read_bytes == 0 ||
        ops->page_program == 0 || ops->erase_cmd == 0) {
        return;
    }
    g_bus.ctx = ops->ctx;
    g_bus.mmio_base = ops->mmio_base;
    g_bus.read_bytes = ops->read_bytes;
    g_bus.page_program = ops->page_program;
    g_bus.erase_cmd = ops->erase_cmd;
    g_ready = true;
}

bool fw_sfc_available(void) {
    return g_ready;
}

bool fw_sfc_read(uint32_t addr, uint8_t *dst, uint32_t len) {
    if (!g_ready || dst == (uint8_t *)0 || !fw_flash_region_allowed(addr, len)) {
        g_stats.rejected_ops++;
        return false;
    }
    if (!g_bus.read_bytes(g_bus.ctx, addr, dst, len)) {
        g_stats.rejected_ops++;
        return false;
    }
    g_stats.reads++;
    return true;
}

bool fw_sfc_program(uint32_t addr, const uint8_t *src, uint32_t len) {
    uint32_t off = 0U;
    if (!g_ready || src == (const uint8_t *)0 || !fw_hal_flash_write_allowed(addr, len)) {
        g_stats.rejected_ops++;
        return false;
    }
    while (off < len) {
        uint32_t cur = addr + off;
        uint32_t page_rem = (uint32_t)FW_SFC_PAGE_BYTES - (cur % (uint32_t)FW_SFC_PAGE_BYTES);
        uint32_t chunk = len - off;
        if (chunk > page_rem) {
            chunk = page_rem;
        }
        if (!g_bus.page_program(g_bus.ctx, cur, &src[off], chunk)) {
            g_stats.rejected_ops++;
            return false;
        }
        g_stats.pages_programmed++;
        off += chunk;
    }
    return true;
}

bool fw_sfc_erase_range(uint32_t addr, uint32_t len) {
    uint32_t cur = addr;
    uint32_t rem = len;

    if (!g_ready || (addr % (uint32_t)FW_SFC_PAGE_BYTES) != 0U ||
        (len % (uint32_t)FW_SFC_PAGE_BYTES) != 0U ||
        !fw_hal_flash_write_allowed(addr, len)) {
        g_stats.rejected_ops++;
        return false;
    }

    while (rem > 0U) {
        if ((cur % (uint32_t)FW_SFC_SECTOR_BYTES) == 0U && rem >= (uint32_t)FW_SFC_SECTOR_BYTES) {
            if (!g_bus.erase_cmd(g_bus.ctx, (uint8_t)FW_SFC_CMD_SECTOR_ERASE, cur)) {
                g_stats.rejected_ops++;
                return false;
            }
            g_stats.sector_erases_0x20++;
            cur += (uint32_t)FW_SFC_SECTOR_BYTES;
            rem -= (uint32_t)FW_SFC_SECTOR_BYTES;
        } else {
            if (!g_bus.erase_cmd(g_bus.ctx, (uint8_t)FW_SFC_CMD_PAGE_ERASE, cur)) {
                g_stats.rejected_ops++;
                return false;
            }
            g_stats.page_erases_0x81++;
            cur += (uint32_t)FW_SFC_PAGE_BYTES;
            rem -= (uint32_t)FW_SFC_PAGE_BYTES;
        }
    }
    return true;
}

static bool sfc_flash_read(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len) {
    (void)ctx;
    return fw_sfc_read(addr, dst, len);
}

static bool sfc_flash_program(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len) {
    (void)ctx;
    return fw_sfc_program(addr, src, len);
}

static bool sfc_flash_erase_sector(void *ctx, uint32_t sector_addr) {
    (void)ctx;
    return fw_sfc_erase_range(sector_addr, (uint32_t)FW_SFC_SECTOR_BYTES);
}

void fw_sfc_as_flash_ops(FwFlashOps *out) {
    if (out == (FwFlashOps *)0) {
        return;
    }
    out->ctx = (void *)0;
    out->read = sfc_flash_read;
    out->program = sfc_flash_program;
    out->erase_sector = sfc_flash_erase_sector;
}

const FwSfcStats *fw_sfc_get_stats(void) {
    return &g_stats;
}
