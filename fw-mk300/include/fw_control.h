#ifndef FW_CONTROL_H
#define FW_CONTROL_H

#include "fw_sysex.h"
#include "dsp_chain.h"

#define FW_NUM_SCENES       4U
#define FW_MAX_SLOT_PARAMS  8U

typedef struct {
    bool  bypassed[DSP_MAX_SLOTS];
    float params[DSP_MAX_SLOTS][FW_MAX_SLOT_PARAMS];
    uint8_t param_count[DSP_MAX_SLOTS];
} FwSceneSnapshot;

typedef struct {
    uint8_t         active_scene;
    FwSceneSnapshot scenes[FW_NUM_SCENES];
    uint8_t         slot_lanes[DSP_MAX_SLOTS]; /* 0=main, 1=A, 2=B */
    float           expr_pedal_norm;
    uint32_t        handled_messages;
    uint32_t        nack_count;
} FwControlState;

void fw_control_init(void);
void fw_control_poll(void);
void fw_control_handle_frame(const FwSysExMessage *msg);

bool fw_control_select_scene(uint8_t scene_idx);
void fw_control_set_expr_pedal(float normalized_0_to_1);
bool fw_control_set_slot_bypass(uint8_t slot_idx, bool bypassed);
bool fw_control_set_param(uint8_t slot_idx, uint8_t param_idx, float value);
bool fw_control_send_tuner_telemetry(uint8_t seq);

const FwControlState *fw_control_get_state(void);

#endif /* FW_CONTROL_H */
