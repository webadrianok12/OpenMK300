#include "fw_hal.h"

#include "fw_flash.h"

static FwHalOps g_hal_ops;
static FwHalStatus g_hal_status;
static FwBootClockSdramInfo g_boot_clocks;
static bool g_hal_registered;

void fw_hal_init(void) {
    g_boot_clocks.sys_clk_hz = (uint32_t)FW_SYS_CLK_HZ;
    g_boot_clocks.lsb_clk_hz = (uint32_t)FW_LSB_CLK_HZ;
    g_boot_clocks.sfc_clk_hz = (uint32_t)FW_SFC_CLK_HZ;
    g_boot_clocks.sdram_clk_hz = (uint32_t)FW_SDRAM_CLK_HZ;
    g_boot_clocks.sdram_base = (uint32_t)FW_SDRAM_BASE;
    g_boot_clocks.sdram_size_bytes = (uint32_t)FW_SDRAM_SIZE_BYTES;
    g_boot_clocks.app_entry_addr = (uint32_t)FW_APP_ENTRY_ADDR;
    g_hal_registered = false;
    g_hal_ops.ctx = (void *)0;
    g_hal_ops.init_clocks_sdram = (bool (*)(void *))0;
    g_hal_ops.init_audio_48k = (bool (*)(void *))0;
    g_hal_ops.init_usb_midi = (bool (*)(void *))0;
    g_hal_ops.init_flash_sfc = (bool (*)(void *))0;

    g_hal_status.clocks_sdram_ready = false;
    g_hal_status.audio_hw_ready = false;
    g_hal_status.usb_midi_hw_ready = false;
    g_hal_status.flash_sfc_ready = false;
    g_hal_status.boot_area_protected = true;
    g_hal_status.flash_write_blocked = true;
}

void fw_hal_register(const FwHalOps *ops) {
    fw_hal_init();
    if (ops == (const FwHalOps *)0) {
        return;
    }
    g_hal_ops.ctx = ops->ctx;
    g_hal_ops.init_clocks_sdram = ops->init_clocks_sdram;
    g_hal_ops.init_audio_48k = ops->init_audio_48k;
    g_hal_ops.init_usb_midi = ops->init_usb_midi;
    g_hal_ops.init_flash_sfc = ops->init_flash_sfc;
    g_hal_registered = true;

    if (g_hal_ops.init_clocks_sdram != (bool (*)(void *))0) {
        g_hal_status.clocks_sdram_ready = g_hal_ops.init_clocks_sdram(g_hal_ops.ctx);
    }
    if (g_hal_ops.init_audio_48k != (bool (*)(void *))0) {
        g_hal_status.audio_hw_ready = g_hal_ops.init_audio_48k(g_hal_ops.ctx);
    }
    if (g_hal_ops.init_usb_midi != (bool (*)(void *))0) {
        g_hal_status.usb_midi_hw_ready = g_hal_ops.init_usb_midi(g_hal_ops.ctx);
    }
    if (g_hal_ops.init_flash_sfc != (bool (*)(void *))0) {
        g_hal_status.flash_sfc_ready = g_hal_ops.init_flash_sfc(g_hal_ops.ctx);
    }
}

const FwHalStatus *fw_hal_get_status(void) {
    return &g_hal_status;
}

const FwBootClockSdramInfo *fw_hal_get_boot_clocks(void) {
    return &g_boot_clocks;
}

void fw_hal_set_flash_write_blocked(bool blocked) {
    g_hal_status.flash_write_blocked = blocked;
}

bool fw_hal_flash_write_allowed(uint32_t addr, uint32_t len) {
    uint64_t end;
    if (len == 0U || g_hal_status.flash_write_blocked || !g_hal_status.boot_area_protected) {
        return false;
    }
    end = (uint64_t)addr + (uint64_t)len;
    if (addr < (uint32_t)FW_BOOT_PROTECTED_SIZE && end > (uint64_t)FW_BOOT_PROTECTED_BASE) {
        return false;
    }
    return fw_flash_region_allowed(addr, len);
}
