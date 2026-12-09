#include "fw_config.h"

extern uint32_t __bss_start;
extern uint32_t __bss_end;

static void fw_zero_bss(void) {
    uint32_t *dst = &__bss_start;
    uint32_t *end = &__bss_end;
    while (dst < end) {
        *dst++ = 0U;
    }
}

__attribute__((section(".text._start")))
void _start(void) {
    fw_zero_bss();
    fw_main();
    for (;;) {
    }
}
