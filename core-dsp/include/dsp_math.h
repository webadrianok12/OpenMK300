#ifndef DSP_MATH_H
#define DSP_MATH_H

#include "dsp_types.h"

/* Pure C99 freestanding f32 math helpers (no external libc or f64). */

static inline float dsp_fabsf(float x) {
    union {
        float f;
        uint32_t u;
    } v;
    v.f = x;
    v.u &= 0x7FFFFFFFu;
    return v.f;
}

static inline float dsp_clampf(float x, float lo, float hi) {
    if (x < lo) {
        return lo;
    }
    if (x > hi) {
        return hi;
    }
    return x;
}

/* Flush NaN, Inf, and subnormals to 0.0f for real-time safety. */
static inline float dsp_sanitize(float x) {
    union {
        float f;
        uint32_t u;
    } v;
    uint32_t exp_bits;
    v.f = x;
    exp_bits = v.u & 0x7F800000u;
    if (exp_bits == 0x7F800000u || exp_bits == 0u) {
        return 0.0f;
    }
    return v.f;
}

static inline float dsp_softclip(float x) {
    float s = dsp_sanitize(x);
    float x2;
    if (s > 3.0f) {
        return 0.985f;
    }
    if (s < -3.0f) {
        return -0.985f;
    }
    x2 = s * s;
    return dsp_clampf(s * (27.0f + x2) / (27.0f + 9.0f * x2), -0.985f, 0.985f);
}

static inline float dsp_exp2f(float x) {
    float clamped = dsp_clampf(x, -126.0f, 126.0f);
    int32_t ipart = (int32_t)clamped;
    float fpart;
    float poly;
    union {
        float f;
        uint32_t u;
    } pow2i;
    if (clamped < 0.0f && (float)ipart != clamped) {
        ipart -= 1;
    }
    fpart = clamped - (float)ipart;
    /* Degree-4 minimax-style approximation of 2^f on [0, 1]. */
    poly = 1.0f + fpart * (0.69314718f + fpart * (0.24022651f + fpart * (0.05550411f + fpart * 0.01112220f)));
    pow2i.u = (uint32_t)(ipart + 127) << 23;
    return pow2i.f * poly;
}

static inline float dsp_expf(float x) {
    return dsp_exp2f(x * 1.44269504f);
}

static inline float dsp_log2f(float x) {
    union {
        float f;
        uint32_t u;
    } v;
    int32_t exp_val;
    float m;
    float y;
    float y2;
    if (x <= 1.0e-30f) {
        return -100.0f;
    }
    v.f = x;
    exp_val = (int32_t)((v.u >> 23) & 0xFFu) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    m = v.f;
    if (m > 1.41421356f) {
        m *= 0.5f;
        exp_val += 1;
    }
    y = (m - 1.0f) / (m + 1.0f);
    y2 = y * y;
    /* 2 * (y + y^3/3 + y^5/5) / ln(2) */
    return (float)exp_val + 2.88539008f * y * (1.0f + y2 * (0.33333334f + y2 * 0.2f));
}

static inline float dsp_log10f(float x) {
    return dsp_log2f(x) * 0.30103000f;
}

static inline float dsp_db_to_lin(float db) {
    return dsp_exp2f(db * 0.16609640f);
}

static inline float dsp_lin_to_db(float lin) {
    return 20.0f * dsp_log10f(dsp_fabsf(lin) + 1.0e-12f);
}

static inline float dsp_sinf(float x) {
    float k;
    float x2;
    /* Range reduction to [-pi, pi]. */
    k = (float)((int32_t)(x * 0.15915494f + (x >= 0.0f ? 0.5f : -0.5f)));
    x -= k * DSP_TWO_PI;
    if (x > 1.57079633f) {
        x = DSP_PI - x;
    } else if (x < -1.57079633f) {
        x = -DSP_PI - x;
    }
    x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333338f + x2 * (-0.0001984127f + x2 * 2.7557319e-6f))));
}

static inline float dsp_cosf(float x) {
    return dsp_sinf(x + 1.57079633f);
}

static inline float dsp_sqrtf(float x) {
    union {
        float f;
        uint32_t u;
    } v;
    float y;
    if (x <= 0.0f) {
        return 0.0f;
    }
    v.f = x;
    v.u = 0x1FBD1DF5u + (v.u >> 1);
    y = v.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

typedef struct {
    float b0;
    float b1;
    float b2;
    float a1;
    float a2;
    float z1;
    float z2;
} DspBiquad;

static inline void dsp_biquad_reset(DspBiquad *bq) {
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

static inline void dsp_biquad_set_unity(DspBiquad *bq) {
    bq->b0 = 1.0f;
    bq->b1 = 0.0f;
    bq->b2 = 0.0f;
    bq->a1 = 0.0f;
    bq->a2 = 0.0f;
    dsp_biquad_reset(bq);
}

static inline void dsp_biquad_update_lpf(DspBiquad *bq, float cutoff_hz, float q) {
    float fc = dsp_clampf(cutoff_hz, 15.0f, 20000.0f);
    float q_safe = (q > 0.1f) ? q : 0.70710678f;
    float w0 = DSP_TWO_PI * fc / DSP_SAMPLE_RATE;
    float cosw = dsp_cosf(w0);
    float alpha = dsp_sinf(w0) / (2.0f * q_safe);
    float inv_a0 = 1.0f / (1.0f + alpha);
    float one_minus_cos = 1.0f - cosw;

    bq->b0 = (0.5f * one_minus_cos) * inv_a0;
    bq->b1 = one_minus_cos * inv_a0;
    bq->b2 = bq->b0;
    bq->a1 = (-2.0f * cosw) * inv_a0;
    bq->a2 = (1.0f - alpha) * inv_a0;
}

static inline void dsp_biquad_set_lpf(DspBiquad *bq, float cutoff_hz, float q) {
    dsp_biquad_update_lpf(bq, cutoff_hz, q);
    dsp_biquad_reset(bq);
}

static inline void dsp_biquad_set_hpf(DspBiquad *bq, float cutoff_hz, float q) {
    float fc = dsp_clampf(cutoff_hz, 15.0f, 20000.0f);
    float q_safe = (q > 0.1f) ? q : 0.70710678f;
    float w0 = DSP_TWO_PI * fc / DSP_SAMPLE_RATE;
    float cosw = dsp_cosf(w0);
    float alpha = dsp_sinf(w0) / (2.0f * q_safe);
    float inv_a0 = 1.0f / (1.0f + alpha);
    float one_plus_cos = 1.0f + cosw;

    bq->b0 = (0.5f * one_plus_cos) * inv_a0;
    bq->b1 = (-one_plus_cos) * inv_a0;
    bq->b2 = bq->b0;
    bq->a1 = (-2.0f * cosw) * inv_a0;
    bq->a2 = (1.0f - alpha) * inv_a0;
    dsp_biquad_reset(bq);
}

static inline float dsp_biquad_process_sample(DspBiquad *bq, float x) {
    float y = bq->b0 * x + bq->z1;
    bq->z1 = bq->b1 * x - bq->a1 * y + bq->z2;
    bq->z2 = bq->b2 * x - bq->a2 * y;
    bq->z1 = dsp_sanitize(bq->z1);
    bq->z2 = dsp_sanitize(bq->z2);
    return dsp_sanitize(y);
}

#endif /* DSP_MATH_H */
