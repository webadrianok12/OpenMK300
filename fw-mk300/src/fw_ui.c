#include "fw_ui.h"

#include "fw_audio.h"

static FwUiDisplayOps g_display_ops;
static bool           g_display_registered = false;
static FwUiViewMode   g_view_mode = FW_UI_VIEW_CHAIN;
static uint8_t        g_preset_idx = 0U;
static char           g_preset_name[FW_PRESET_NAME_LEN + 1U];
static uint8_t        g_selected_visible_idx = 0U;

static void copy_str_n(char *dst, uint32_t dst_cap, const char *src) {
    uint32_t i = 0U;
    if (dst == (char *)0 || dst_cap == 0U) {
        return;
    }
    if (src != (const char *)0) {
        while (i + 1U < dst_cap && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    while (i < dst_cap) {
        dst[i] = '\0';
        i++;
    }
}

static void append_str(char *dst, uint32_t dst_cap, uint32_t *pos, const char *src) {
    uint32_t i = 0U;
    if (dst == (char *)0 || pos == (uint32_t *)0 || src == (const char *)0) {
        return;
    }
    while (src[i] != '\0' && (*pos + 1U) < dst_cap) {
        dst[*pos] = src[i];
        (*pos)++;
        i++;
    }
    if (*pos < dst_cap) {
        dst[*pos] = '\0';
    }
}

static void append_u32(char *dst, uint32_t dst_cap, uint32_t *pos, uint32_t val) {
    char tmp[12];
    uint32_t n = 0U;
    if (val == 0U) {
        if ((*pos + 1U) < dst_cap) {
            dst[*pos] = '0';
            (*pos)++;
            dst[*pos] = '\0';
        }
        return;
    }
    while (val > 0U && n < (uint32_t)sizeof(tmp)) {
        tmp[n++] = (char)('0' + (val % 10U));
        val /= 10U;
    }
    while (n > 0U && (*pos + 1U) < dst_cap) {
        n--;
        dst[*pos] = tmp[n];
        (*pos)++;
    }
    if (*pos < dst_cap) {
        dst[*pos] = '\0';
    }
}

static void append_signed_cents(char *dst, uint32_t dst_cap, uint32_t *pos, float cents) {
    int32_t rounded;
    uint32_t mag;
    if (cents >= 0.0f) {
        rounded = (int32_t)(cents + 0.5f);
        if ((*pos + 1U) < dst_cap) {
            dst[*pos] = '+';
            (*pos)++;
        }
        mag = (uint32_t)rounded;
    } else {
        rounded = (int32_t)(-cents + 0.5f);
        if ((*pos + 1U) < dst_cap) {
            dst[*pos] = '-';
            (*pos)++;
        }
        mag = (uint32_t)rounded;
    }
    append_u32(dst, dst_cap, pos, mag);
    append_str(dst, dst_cap, pos, "c");
}

static void format_midi_note(int32_t midi_note, bool active, char out[8]) {
    static const char *const k_notes[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    uint32_t pos = 0U;
    int32_t pc;
    int32_t oct;

    if (!active || midi_note < 0 || midi_note > 127) {
        copy_str_n(out, 8U, "---");
        return;
    }

    pc = midi_note % 12;
    oct = (midi_note / 12) - 1;
    append_str(out, 8U, &pos, k_notes[pc]);
    if (oct < 0) {
        if (pos + 1U < 8U) {
            out[pos++] = '-';
        }
        append_u32(out, 8U, &pos, (uint32_t)(-oct));
    } else {
        append_u32(out, 8U, &pos, (uint32_t)oct);
    }
}

const char *fw_ui_slot_label(DspSlotType type) {
    switch (type) {
        case DSP_SLOT_GAIN_EQ:      return "EQ";
        case DSP_SLOT_NOISE_GATE:   return "GATE";
        case DSP_SLOT_COMPRESSOR:   return "COMP";
        case DSP_SLOT_SUB_OCTAVER:  return "OCT";
        case DSP_SLOT_PITCH_SHIFTER:return "PITCH";
        case DSP_SLOT_BASS_SYNTH:   return "SYNTH";
        case DSP_SLOT_CAB_IR:       return "CAB";
        case DSP_SLOT_AMP_NAM:      return "AMP";
        case DSP_SLOT_TUNER:        return "TUNER";
        case DSP_SLOT_SPLIT:        return "SPLIT";
        case DSP_SLOT_BRANCH_B:     return "BR-B";
        case DSP_SLOT_MERGE:        return "MERGE";
        case DSP_SLOT_EMPTY:
        default:                    return "";
    }
}

void fw_ui_init(void) {
    g_display_registered = false;
    g_display_ops.name = (const char *)0;
    g_display_ops.ctx = (void *)0;
    g_display_ops.width = 0U;
    g_display_ops.height = 0U;
    g_display_ops.begin_frame = (void (*)(void *))0;
    g_display_ops.fill_rect = (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0;
    g_display_ops.draw_rect = (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0;
    g_display_ops.draw_text = (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0;
    g_display_ops.end_frame = (void (*)(void *))0;

    g_view_mode = FW_UI_VIEW_CHAIN;
    g_preset_idx = 0U;
    copy_str_n(g_preset_name, sizeof(g_preset_name), "MK300 BASS");
    g_selected_visible_idx = 0U;
}

void fw_ui_register_display(const FwUiDisplayOps *ops) {
    if (ops == (const FwUiDisplayOps *)0 || ops->width == 0U || ops->height == 0U) {
        g_display_registered = false;
        return;
    }
    g_display_ops.name = ops->name;
    g_display_ops.ctx = ops->ctx;
    g_display_ops.width = ops->width;
    g_display_ops.height = ops->height;
    g_display_ops.begin_frame = ops->begin_frame;
    g_display_ops.fill_rect = ops->fill_rect;
    g_display_ops.draw_rect = ops->draw_rect;
    g_display_ops.draw_text = ops->draw_text;
    g_display_ops.end_frame = ops->end_frame;
    g_display_registered = true;
}

void fw_ui_set_preset_info(uint8_t preset_idx, const char *name) {
    g_preset_idx = (uint8_t)(preset_idx % FW_PRESET_COUNT);
    if (name != (const char *)0 && name[0] != '\0') {
        copy_str_n(g_preset_name, sizeof(g_preset_name), name);
    } else {
        copy_str_n(g_preset_name, sizeof(g_preset_name), "PRESET");
    }
}

void fw_ui_set_view(FwUiViewMode view) {
    g_view_mode = (view == FW_UI_VIEW_TUNER) ? FW_UI_VIEW_TUNER : FW_UI_VIEW_CHAIN;
}

FwUiViewMode fw_ui_get_view(void) {
    return g_view_mode;
}

void fw_ui_sync_snapshot(FwUiSnapshot *out) {
    const DspChain *chain = fw_audio_get_chain();
    const FwControlState *ctrl = fw_control_get_state();
    const FwAudioStats *stats = fw_audio_get_stats();
    uint8_t s;
    uint8_t count = 0U;
    bool ab_split = false;

    if (out == (FwUiSnapshot *)0) {
        return;
    }

    out->view = g_view_mode;
    out->preset_idx = g_preset_idx;
    copy_str_n(out->preset_name, sizeof(out->preset_name), g_preset_name);
    out->scene_number = (uint8_t)(ctrl->active_scene + 1U);
    out->show_volume_indicator = false;

    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        DspSlotType type = chain->slots[s].type;
        if (type == DSP_SLOT_EMPTY || type == DSP_SLOT_SPLIT ||
            type == DSP_SLOT_MERGE || type == DSP_SLOT_TUNER) {
            if (type == DSP_SLOT_SPLIT || type == DSP_SLOT_MERGE) {
                ab_split = true;
            }
            continue;
        }
        {
            FwUiVisibleBlock *blk = &out->blocks[count];
            uint8_t raw_lane = ctrl->slot_lanes[s];
            FwUiLane lane = FW_UI_LANE_MAIN;
            if (raw_lane == 1U) {
                lane = FW_UI_LANE_A;
            } else if (raw_lane == 2U || type == DSP_SLOT_BRANCH_B) {
                lane = FW_UI_LANE_B;
            }
            if (type == DSP_SLOT_BRANCH_B || lane != FW_UI_LANE_MAIN) {
                ab_split = true;
            }
            blk->slot_idx = s;
            blk->type = type;
            blk->lane = lane;
            blk->bypassed = chain->slots[s].bypassed;
            blk->selected = false;
            copy_str_n(blk->label, sizeof(blk->label), fw_ui_slot_label(type));
            count++;
        }
    }

    out->has_ab_split = ab_split;
    out->block_count = count;
    if (count == 0U) {
        g_selected_visible_idx = 0U;
        out->selected_visible_idx = 0U;
    } else {
        if (g_selected_visible_idx >= count) {
            g_selected_visible_idx = (uint8_t)(count - 1U);
        }
        out->selected_visible_idx = g_selected_visible_idx;
        out->blocks[g_selected_visible_idx].selected = true;
    }

    out->tuner.active = stats->tuner_active;
    out->tuner.midi_note = stats->tuner_midi_note;
    out->tuner.freq_hz = stats->tuner_freq_hz;
    out->tuner.cents = stats->tuner_cents;
    out->tuner.confidence = stats->tuner_confidence;
    out->tuner.in_tune = stats->tuner_active &&
                         stats->tuner_confidence >= 0.5f &&
                         stats->tuner_cents >= -2.0f &&
                         stats->tuner_cents <= 2.0f;
    format_midi_note(stats->tuner_midi_note, stats->tuner_active, out->tuner.note_name);
}

bool fw_ui_handle_event(FwUiInputEvent evt) {
    FwUiSnapshot snap;
    fw_ui_sync_snapshot(&snap);

    switch (evt) {
        case FW_UI_EVT_TOGGLE_TUNER:
            g_view_mode = (g_view_mode == FW_UI_VIEW_TUNER) ? FW_UI_VIEW_CHAIN : FW_UI_VIEW_TUNER;
            return true;

        case FW_UI_EVT_PREV_BLOCK:
            if (snap.block_count == 0U) {
                return false;
            }
            if (g_selected_visible_idx == 0U) {
                g_selected_visible_idx = (uint8_t)(snap.block_count - 1U);
            } else {
                g_selected_visible_idx--;
            }
            return true;

        case FW_UI_EVT_NEXT_BLOCK:
            if (snap.block_count == 0U) {
                return false;
            }
            g_selected_visible_idx = (uint8_t)((g_selected_visible_idx + 1U) % snap.block_count);
            return true;

        case FW_UI_EVT_TOGGLE_BYPASS:
            if (snap.block_count == 0U || g_view_mode != FW_UI_VIEW_CHAIN) {
                return false;
            }
            {
                const FwUiVisibleBlock *blk = &snap.blocks[snap.selected_visible_idx];
                return fw_control_set_slot_bypass(blk->slot_idx, !blk->bypassed);
            }

        case FW_UI_EVT_PREV_SCENE:
            {
                uint8_t cur = (uint8_t)(snap.scene_number - 1U);
                uint8_t prev = (cur == 0U) ? (uint8_t)(FW_NUM_SCENES - 1U) : (uint8_t)(cur - 1U);
                return fw_control_select_scene(prev);
            }

        case FW_UI_EVT_NEXT_SCENE:
            {
                uint8_t cur = (uint8_t)(snap.scene_number - 1U);
                uint8_t next = (uint8_t)((cur + 1U) % FW_NUM_SCENES);
                return fw_control_select_scene(next);
            }

        case FW_UI_EVT_SELECT_SCENE_1: return fw_control_select_scene(0U);
        case FW_UI_EVT_SELECT_SCENE_2: return fw_control_select_scene(1U);
        case FW_UI_EVT_SELECT_SCENE_3: return fw_control_select_scene(2U);
        case FW_UI_EVT_SELECT_SCENE_4: return fw_control_select_scene(3U);

        case FW_UI_EVT_PREV_PRESET:
            g_preset_idx = (g_preset_idx == 0U) ? (uint8_t)(FW_PRESET_COUNT - 1U) : (uint8_t)(g_preset_idx - 1U);
            return true;

        case FW_UI_EVT_NEXT_PRESET:
            g_preset_idx = (uint8_t)((g_preset_idx + 1U) % FW_PRESET_COUNT);
            return true;

        case FW_UI_EVT_NONE:
        default:
            return false;
    }
}

static void render_header(const FwUiSnapshot *snap, uint16_t w) {
    char header_txt[48];
    uint32_t pos = 0U;
    uint16_t scene_x;
    uint8_t sc;

    if (g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
        g_display_ops.fill_rect(g_display_ops.ctx, 0U, 0U, w, 36U, FW_UI_COLOR_SURFACE);
    }

    append_str(header_txt, sizeof(header_txt), &pos, "P");
    append_u32(header_txt, sizeof(header_txt), &pos, (uint32_t)(snap->preset_idx + 1U));
    append_str(header_txt, sizeof(header_txt), &pos, " ");
    append_str(header_txt, sizeof(header_txt), &pos, snap->preset_name);

    if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
        g_display_ops.draw_text(g_display_ops.ctx, 10U, 10U, header_txt, FW_UI_COLOR_TEXT);
    }

    scene_x = (w > 120U) ? (uint16_t)(w - 116U) : 10U;
    for (sc = 1U; sc <= FW_NUM_SCENES; ++sc) {
        char sc_txt[4];
        uint32_t spos = 0U;
        uint16_t bx = (uint16_t)(scene_x + (uint16_t)((sc - 1U) * 28U));
        bool active = (snap->scene_number == sc);
        uint32_t bg = active ? FW_UI_COLOR_ACTIVE : FW_UI_COLOR_BYPASS;
        uint32_t fg = active ? FW_UI_COLOR_BG : FW_UI_COLOR_TEXT;

        append_str(sc_txt, sizeof(sc_txt), &spos, "S");
        append_u32(sc_txt, sizeof(sc_txt), &spos, (uint32_t)sc);

        if (g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
            g_display_ops.fill_rect(g_display_ops.ctx, bx, 6U, 24U, 24U, bg);
        }
        if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
            g_display_ops.draw_text(g_display_ops.ctx, (uint16_t)(bx + 4U), 10U, sc_txt, fg);
        }
    }
}

static void render_chain_view(const FwUiSnapshot *snap, uint16_t w, uint16_t h) {
    uint8_t i;
    uint16_t margin = 10U;
    uint16_t gap = 6U;
    uint16_t cols = 4U;
    uint16_t card_w;
    uint16_t card_h = 54U;
    uint16_t start_y = 48U;

    if (snap->block_count == 0U) {
        if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
            g_display_ops.draw_text(g_display_ops.ctx, 12U, (uint16_t)(h / 2U), "CHAIN EMPTY", FW_UI_COLOR_MUTED);
        }
        return;
    }

    if (w > (uint16_t)(margin * 2U + gap * (cols - 1U))) {
        card_w = (uint16_t)((w - margin * 2U - gap * (cols - 1U)) / cols);
    } else {
        card_w = 60U;
    }

    for (i = 0U; i < snap->block_count; ++i) {
        const FwUiVisibleBlock *blk = &snap->blocks[i];
        uint16_t col = (uint16_t)(i % cols);
        uint16_t row = (uint16_t)(i / cols);
        uint16_t x = (uint16_t)(margin + col * (card_w + gap));
        uint16_t y = (uint16_t)(start_y + row * (card_h + gap));
        uint32_t border = blk->bypassed ? FW_UI_COLOR_BYPASS : FW_UI_COLOR_ACTIVE;
        uint32_t txt_col = blk->bypassed ? FW_UI_COLOR_MUTED : FW_UI_COLOR_TEXT;

        if (y + card_h > h) {
            break;
        }
        if (g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
            g_display_ops.fill_rect(g_display_ops.ctx, x, y, card_w, card_h, FW_UI_COLOR_SURFACE);
        }
        if (g_display_ops.draw_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
            g_display_ops.draw_rect(g_display_ops.ctx, x, y, card_w, card_h,
                                    blk->selected ? FW_UI_COLOR_TEXT : border);
        }
        if (blk->lane != FW_UI_LANE_MAIN &&
            g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
            uint32_t lane_col = (blk->lane == FW_UI_LANE_A) ? FW_UI_COLOR_SPLIT_A : FW_UI_COLOR_SPLIT_B;
            g_display_ops.fill_rect(g_display_ops.ctx, x, y, 4U, card_h, lane_col);
        }
        if (g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
            uint32_t led_col = blk->bypassed ? FW_UI_COLOR_BYPASS : FW_UI_COLOR_ACTIVE;
            g_display_ops.fill_rect(g_display_ops.ctx, (uint16_t)(x + card_w - 12U), (uint16_t)(y + 8U), 5U, 5U, led_col);
        }
        if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
            g_display_ops.draw_text(g_display_ops.ctx, (uint16_t)(x + 8U), (uint16_t)(y + 20U), blk->label, txt_col);
        }
    }
}

static void render_tuner_view(const FwUiSnapshot *snap, uint16_t w, uint16_t h) {
    char cents_txt[16];
    uint32_t pos = 0U;
    uint32_t accent = snap->tuner.in_tune ? FW_UI_COLOR_TUNER_OK : FW_UI_COLOR_TUNER_OFF;
    uint16_t cx = (uint16_t)(w / 2U);
    uint16_t cy = (uint16_t)(h / 2U);

    if (!snap->tuner.active) {
        accent = FW_UI_COLOR_MUTED;
    }

    if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
        g_display_ops.draw_text(g_display_ops.ctx, 12U, 46U, "TUNER", FW_UI_COLOR_MUTED);
        g_display_ops.draw_text(g_display_ops.ctx, (uint16_t)(cx > 24U ? cx - 24U : 12U),
                                (uint16_t)(cy > 20U ? cy - 20U : 60U),
                                snap->tuner.note_name, accent);
    }

    if (snap->tuner.active) {
        append_signed_cents(cents_txt, sizeof(cents_txt), &pos, snap->tuner.cents);
        if (g_display_ops.draw_text != (void (*)(void *, uint16_t, uint16_t, const char *, uint32_t))0) {
            g_display_ops.draw_text(g_display_ops.ctx, (uint16_t)(cx > 24U ? cx - 24U : 12U),
                                    (uint16_t)(cy + 12U), cents_txt, FW_UI_COLOR_TEXT);
        }
    }
}

void fw_ui_render(void) {
    FwUiSnapshot snap;
    uint16_t w;
    uint16_t h;

    if (!g_display_registered) {
        return;
    }

    w = g_display_ops.width;
    h = g_display_ops.height;
    fw_ui_sync_snapshot(&snap);

    if (g_display_ops.begin_frame != (void (*)(void *))0) {
        g_display_ops.begin_frame(g_display_ops.ctx);
    }
    if (g_display_ops.fill_rect != (void (*)(void *, uint16_t, uint16_t, uint16_t, uint16_t, uint32_t))0) {
        g_display_ops.fill_rect(g_display_ops.ctx, 0U, 0U, w, h, FW_UI_COLOR_BG);
    }

    render_header(&snap, w);
    if (snap.view == FW_UI_VIEW_TUNER) {
        render_tuner_view(&snap, w, h);
    } else {
        render_chain_view(&snap, w, h);
    }

    if (g_display_ops.end_frame != (void (*)(void *))0) {
        g_display_ops.end_frame(g_display_ops.ctx);
    }
}
