#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fw_audio.h"
#include "fw_control.h"
#include "fw_hal.h"
#include "fw_sfc.h"
#include "fw_transport.h"
#include "fw_ui.h"
#include "fw_usb_midi.h"

typedef struct {
    uint32_t begin_count;
    uint32_t end_count;
    uint32_t fill_count;
    uint32_t rect_count;
    uint32_t text_count;
    bool     saw_volume_text;
    bool     saw_tuner_cents;
    bool     saw_scene_2;
    bool     saw_preset;
    bool     saw_on_byp_text;
    bool     saw_split_merge_text;
} MockDisplayLog;

static void mock_begin(void *ctx) {
    MockDisplayLog *log = (MockDisplayLog *)ctx;
    log->begin_count++;
}

static void mock_end(void *ctx) {
    MockDisplayLog *log = (MockDisplayLog *)ctx;
    log->end_count++;
}

static void mock_fill(void *ctx, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb) {
    MockDisplayLog *log = (MockDisplayLog *)ctx;
    (void)x; (void)y; (void)w; (void)h; (void)rgb;
    log->fill_count++;
}

static void mock_rect(void *ctx, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb) {
    MockDisplayLog *log = (MockDisplayLog *)ctx;
    (void)x; (void)y; (void)w; (void)h; (void)rgb;
    log->rect_count++;
}

static void mock_text(void *ctx, uint16_t x, uint16_t y, const char *text, uint32_t rgb) {
    MockDisplayLog *log = (MockDisplayLog *)ctx;
    (void)x; (void)y; (void)rgb;
    log->text_count++;
    if (text == NULL) {
        return;
    }
    if (strstr(text, "VOL") != NULL || strstr(text, "vol") != NULL || strstr(text, "%") != NULL) {
        log->saw_volume_text = true;
    }
    if (strstr(text, "c") != NULL && (text[0] == '+' || text[0] == '-')) {
        log->saw_tuner_cents = true;
    }
    if (strcmp(text, "S2") == 0) {
        log->saw_scene_2 = true;
    }
    if (strncmp(text, "P2 ", 3) == 0) {
        log->saw_preset = true;
    }
    if (strcmp(text, "BYP") == 0 || strcmp(text, "ON") == 0) {
        log->saw_on_byp_text = true;
    }
    if (strcmp(text, "SPLIT") == 0 || strcmp(text, "MERGE") == 0 || strcmp(text, "TUNER") == 0) {
        log->saw_split_merge_text = true;
    }
}

static void setup_system(void) {
    fw_hal_init();
    fw_sfc_init();
    fw_audio_init();
    fw_usb_midi_init();
    fw_transport_init();
    fw_control_init();
    fw_ui_init();
}

int main(void) {
    FwUiSnapshot snap;
    MockDisplayLog log;
    FwUiDisplayOps disp;
    DspChain *chain;
    uint8_t i;

    setup_system();
    chain = fw_audio_get_chain();

    /* 1. Somente blocos presentes na cadeia (sem slots vazios) + divisao A/B */
    fw_ui_sync_snapshot(&snap);
    assert(snap.view == FW_UI_VIEW_CHAIN);
    assert(snap.show_volume_indicator == false);
    assert(snap.block_count > 0U);
    assert(snap.block_count < DSP_MAX_SLOTS);
    assert(snap.has_ab_split == true);
    for (i = 0U; i < snap.block_count; ++i) {
        assert(snap.blocks[i].type != DSP_SLOT_EMPTY);
        assert(snap.blocks[i].type != DSP_SLOT_SPLIT);
        assert(snap.blocks[i].type != DSP_SLOT_MERGE);
        assert(snap.blocks[i].type != DSP_SLOT_TUNER);
    }

    /* 2. Alternar ativo vs. bypass + Preset + Cena 1..4 */
    fw_ui_set_preset_info(1U, "SLAP B");
    assert(fw_ui_handle_event(FW_UI_EVT_SELECT_SCENE_2));
    {
        bool before = snap.blocks[0].bypassed;
        assert(fw_ui_handle_event(FW_UI_EVT_TOGGLE_BYPASS));
        fw_ui_sync_snapshot(&snap);
        assert(snap.blocks[0].bypassed == !before);
        assert(chain->slots[snap.blocks[0].slot_idx].bypassed == !before);
    }
    assert(snap.scene_number == 2U);
    assert(snap.preset_idx == 1U);
    assert(strcmp(snap.preset_name, "SLAP B") == 0);

    /* Navegar para proximo bloco visivel e voltar */
    assert(fw_ui_handle_event(FW_UI_EVT_NEXT_BLOCK));
    fw_ui_sync_snapshot(&snap);
    assert(snap.selected_visible_idx == 1U);
    assert(fw_ui_handle_event(FW_UI_EVT_PREV_BLOCK));
    fw_ui_sync_snapshot(&snap);
    assert(snap.selected_visible_idx == 0U);

    /* 3. Pedal de expressao altera pos-ganho sem exibir indicador de volume na UI */
    fw_control_set_expr_pedal(0.35f);
    memset(&log, 0, sizeof(log));
    disp.name = "mock-anagram";
    disp.ctx = &log;
    disp.width = 480U;
    disp.height = 320U;
    disp.begin_frame = mock_begin;
    disp.fill_rect = mock_fill;
    disp.draw_rect = mock_rect;
    disp.draw_text = mock_text;
    disp.end_frame = mock_end;
    fw_ui_register_display(&disp);

    fw_ui_render();
    assert(log.begin_count == 1U);
    assert(log.end_count == 1U);
    assert(log.saw_volume_text == false);
    assert(log.saw_tuner_cents == false);
    assert(log.saw_scene_2 == true);
    assert(log.saw_preset == true);
    assert(log.saw_on_byp_text == false);
    assert(log.saw_split_merge_text == false);

    /* 4. Afinador sob demanda (view dedicada) */
    {
        float sine[FW_AUDIO_BLOCK_FRAMES];
        uint32_t blk;
        uint32_t k;
        float phase = 0.0f;
        const float step = 2.0f * 3.14159265f * 55.0f / (float)FW_AUDIO_SAMPLE_RATE;

        /* Garante que o bloco TUNER na cadeia esteja ativo para alimentar TUNER_TELEMETRY */
        for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
            if (chain->slots[i].type == DSP_SLOT_TUNER) {
                fw_control_set_slot_bypass(i, false);
            } else if (chain->slots[i].type != DSP_SLOT_EMPTY) {
                fw_control_set_slot_bypass(i, true);
            }
        }
        for (blk = 0U; blk < 80U; ++blk) {
            for (k = 0U; k < FW_AUDIO_BLOCK_FRAMES; ++k) {
                sine[k] = 0.5f * sinf(phase);
                phase += step;
            }
            fw_audio_process_block(sine, FW_AUDIO_BLOCK_FRAMES);
        }
    }

    assert(fw_ui_handle_event(FW_UI_EVT_TOGGLE_TUNER));
    assert(fw_ui_get_view() == FW_UI_VIEW_TUNER);
    fw_ui_sync_snapshot(&snap);
    assert(snap.tuner.active == true);
    assert(strcmp(snap.tuner.note_name, "A1") == 0);

    memset(&log, 0, sizeof(log));
    fw_ui_render();
    assert(log.saw_volume_text == false);
    assert(log.saw_tuner_cents == true);

    /* Sair do afinador volta para tela da cadeia */
    assert(fw_ui_handle_event(FW_UI_EVT_TOGGLE_TUNER));
    assert(fw_ui_get_view() == FW_UI_VIEW_CHAIN);

    printf("All fw-mk300 UI Anagram tests passed.\n");
    return 0;
}
