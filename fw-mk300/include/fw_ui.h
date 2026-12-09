#ifndef FW_UI_H
#define FW_UI_H

#include "dsp_chain.h"
#include "fw_control.h"

/* Paleta Minimalista Anagram (RGB888, alto contraste para palco) */
#define FW_UI_COLOR_BG        0x0B0D10UL
#define FW_UI_COLOR_SURFACE   0x161A22UL
#define FW_UI_COLOR_TEXT      0xF4F6FAUL
#define FW_UI_COLOR_MUTED     0x6E7787UL
#define FW_UI_COLOR_ACTIVE    0x00E5A8UL
#define FW_UI_COLOR_BYPASS    0x2A313DUL
#define FW_UI_COLOR_SPLIT_A   0x38BDF8UL
#define FW_UI_COLOR_SPLIT_B   0xF59E0BUL
#define FW_UI_COLOR_TUNER_OK  0x22C55EUL
#define FW_UI_COLOR_TUNER_OFF 0xEF4444UL

typedef enum {
    FW_UI_VIEW_CHAIN = 0,
    FW_UI_VIEW_TUNER = 1
} FwUiViewMode;

typedef enum {
    FW_UI_LANE_MAIN = 0,
    FW_UI_LANE_A    = 1,
    FW_UI_LANE_B    = 2
} FwUiLane;

typedef enum {
    FW_UI_EVT_NONE = 0,
    FW_UI_EVT_PREV_BLOCK,
    FW_UI_EVT_NEXT_BLOCK,
    FW_UI_EVT_TOGGLE_BYPASS,
    FW_UI_EVT_PREV_SCENE,
    FW_UI_EVT_NEXT_SCENE,
    FW_UI_EVT_SELECT_SCENE_1,
    FW_UI_EVT_SELECT_SCENE_2,
    FW_UI_EVT_SELECT_SCENE_3,
    FW_UI_EVT_SELECT_SCENE_4,
    FW_UI_EVT_PREV_PRESET,
    FW_UI_EVT_NEXT_PRESET,
    FW_UI_EVT_TOGGLE_TUNER
} FwUiInputEvent;

/*
 * Interface desacoplada de display (LVGL/JLVG/DMA2D no AC792N ou SDL2 no PC).
 * Nao assume controlador LCD, resolucao fixa nem pinos GPIO nao confirmados.
 */
typedef struct {
    const char *name;
    void       *ctx;
    uint16_t    width;
    uint16_t    height;
    void (*begin_frame)(void *ctx);
    void (*fill_rect)(void *ctx, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb888);
    void (*draw_rect)(void *ctx, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb888);
    void (*draw_text)(void *ctx, uint16_t x, uint16_t y, const char *text, uint32_t rgb888);
    void (*end_frame)(void *ctx);
} FwUiDisplayOps;

typedef struct {
    uint8_t     slot_idx;
    DspSlotType type;
    FwUiLane    lane;
    bool        bypassed;
    bool        selected;
    char        label[16];
} FwUiVisibleBlock;

typedef struct {
    bool    active;
    bool    in_tune;
    int32_t midi_note;
    float   freq_hz;
    float   cents;
    float   confidence;
    char    note_name[8];
} FwUiTunerView;

typedef struct {
    FwUiViewMode     view;
    uint8_t          preset_idx;
    char             preset_name[FW_PRESET_NAME_LEN + 1U];
    uint8_t          scene_number; /* 1..4 */
    bool             has_ab_split;
    bool             show_volume_indicator; /* Sempre false: volume no pedal de expressao */
    uint8_t          block_count;
    uint8_t          selected_visible_idx;
    FwUiVisibleBlock blocks[DSP_MAX_SLOTS];
    FwUiTunerView    tuner;
} FwUiSnapshot;

void fw_ui_init(void);
void fw_ui_register_display(const FwUiDisplayOps *ops);
void fw_ui_set_preset_info(uint8_t preset_idx, const char *name);
void fw_ui_set_view(FwUiViewMode view);
FwUiViewMode fw_ui_get_view(void);
bool fw_ui_handle_event(FwUiInputEvent evt);
void fw_ui_sync_snapshot(FwUiSnapshot *out);
void fw_ui_render(void);
const char *fw_ui_slot_label(DspSlotType type);

#endif /* FW_UI_H */
