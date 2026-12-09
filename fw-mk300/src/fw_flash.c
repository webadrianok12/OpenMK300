#include "fw_flash.h"

static FwFlashOps g_ops;
static bool g_registered;

void fw_flash_register(const FwFlashOps *ops) {
    if (ops == (const FwFlashOps *)0 || ops->read == 0 || ops->program == 0 || ops->erase_sector == 0) {
        g_registered = false;
        return;
    }
    g_ops = *ops;
    g_registered = true;
}

void fw_flash_unregister(void) {
    g_registered = false;
}

bool fw_flash_available(void) {
    return g_registered;
}

static bool in_range(uint32_t addr, uint32_t len, uint32_t base, uint32_t size) {
    return addr >= base && len <= size && (addr - base) <= (size - len);
}

bool fw_flash_region_allowed(uint32_t addr, uint32_t len) {
    if (len == 0U) {
        return false;
    }
    return in_range(addr, len, (uint32_t)FW_VM_BASE_ADDR, (uint32_t)FW_VM_SIZE_BYTES) ||
           in_range(addr, len, (uint32_t)FW_USR_BASE_ADDR, (uint32_t)FW_USR_SIZE_BYTES);
}

bool fw_flash_read(uint32_t addr, uint8_t *dst, uint32_t len) {
    if (!g_registered || dst == (uint8_t *)0 || !fw_flash_region_allowed(addr, len)) {
        return false;
    }
    return g_ops.read(g_ops.ctx, addr, dst, len);
}

bool fw_flash_program(uint32_t addr, const uint8_t *src, uint32_t len) {
    if (!g_registered || src == (const uint8_t *)0 || !fw_flash_region_allowed(addr, len)) {
        return false;
    }
    return g_ops.program(g_ops.ctx, addr, src, len);
}

bool fw_flash_erase(uint32_t addr, uint32_t len) {
    uint32_t a;
    if (!g_registered || (addr % (uint32_t)FW_FLASH_SECTOR_BYTES) != 0U ||
        (len % (uint32_t)FW_FLASH_SECTOR_BYTES) != 0U || !fw_flash_region_allowed(addr, len)) {
        return false;
    }
    for (a = addr; a < addr + len; a += (uint32_t)FW_FLASH_SECTOR_BYTES) {
        if (!g_ops.erase_sector(g_ops.ctx, a)) {
            return false;
        }
    }
    return true;
}
