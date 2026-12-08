#include "wav_io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

int wav_read_mono_f32(const char *path, WavData *out) {
    FILE *fp = fopen(path, "rb");
    uint8_t riff_hdr[12];
    uint16_t audio_fmt = 0;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits_per_sample = 0;
    uint8_t *raw_data = NULL;
    uint32_t data_size = 0;
    size_t frames = 0;
    float *samples = NULL;

    if (!fp || !out) {
        if (fp) {
            fclose(fp);
        }
        return -1;
    }
    memset(out, 0, sizeof(*out));

    if (fread(riff_hdr, 1, 12, fp) != 12 ||
        memcmp(riff_hdr, "RIFF", 4) != 0 ||
        memcmp(riff_hdr + 8, "WAVE", 4) != 0) {
        fclose(fp);
        return -1;
    }

    for (;;) {
        uint8_t chdr[8];
        uint32_t csize;
        if (fread(chdr, 1, 8, fp) != 8) {
            break;
        }
        csize = read_u32_le(chdr + 4);
        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            uint8_t fmt_buf[16];
            if (fread(fmt_buf, 1, 16, fp) != 16) {
                free(raw_data);
                fclose(fp);
                return -1;
            }
            audio_fmt = read_u16_le(fmt_buf);
            channels = read_u16_le(fmt_buf + 2);
            sample_rate = read_u32_le(fmt_buf + 4);
            bits_per_sample = read_u16_le(fmt_buf + 14);
            if (csize > 16) {
                fseek(fp, (long)(csize - 16), SEEK_CUR);
            }
        } else if (memcmp(chdr, "data", 4) == 0) {
            free(raw_data);
            raw_data = (uint8_t *)malloc(csize > 0 ? csize : 1);
            if (!raw_data) {
                fclose(fp);
                return -1;
            }
            if (csize > 0 && fread(raw_data, 1, csize, fp) != csize) {
                free(raw_data);
                fclose(fp);
                return -1;
            }
            data_size = csize;
        } else {
            fseek(fp, (long)csize, SEEK_CUR);
        }
        if (csize & 1u) {
            fseek(fp, 1, SEEK_CUR);
        }
    }
    fclose(fp);

    if (!raw_data || channels == 0 || (audio_fmt != 1 && audio_fmt != 3)) {
        free(raw_data);
        return -1;
    }

    if (audio_fmt == 3 && bits_per_sample == 32) {
        size_t i;
        frames = data_size / (4u * channels);
        samples = (float *)malloc((frames > 0 ? frames : 1) * sizeof(float));
        if (!samples) {
            free(raw_data);
            return -1;
        }
        for (i = 0; i < frames; ++i) {
            union {
                uint32_t u;
                float f;
            } conv;
            conv.u = read_u32_le(raw_data + i * 4u * channels);
            samples[i] = conv.f;
        }
    } else if (audio_fmt == 1 && bits_per_sample == 16) {
        size_t i;
        frames = data_size / (2u * channels);
        samples = (float *)malloc((frames > 0 ? frames : 1) * sizeof(float));
        if (!samples) {
            free(raw_data);
            return -1;
        }
        for (i = 0; i < frames; ++i) {
            int16_t s = (int16_t)read_u16_le(raw_data + i * 2u * channels);
            samples[i] = (float)s / 32768.0f;
        }
    } else {
        free(raw_data);
        return -1;
    }

    free(raw_data);
    out->sample_rate = sample_rate;
    out->channels = channels;
    out->num_frames = frames;
    out->samples = samples;
    return 0;
}

int wav_write_mono_f32(const char *path, uint32_t sample_rate, const float *samples, size_t num_frames) {
    FILE *fp = fopen(path, "wb");
    uint8_t hdr[44];
    uint32_t data_bytes = (uint32_t)(num_frames * 4u);
    uint32_t riff_size = 36u + data_bytes;
    size_t i;

    if (!fp) {
        return -1;
    }

    memcpy(hdr + 0, "RIFF", 4);
    write_u32_le(hdr + 4, riff_size);
    memcpy(hdr + 8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    write_u32_le(hdr + 16, 16u);
    write_u16_le(hdr + 20, 3u); /* IEEE float */
    write_u16_le(hdr + 22, 1u); /* mono */
    write_u32_le(hdr + 24, sample_rate);
    write_u32_le(hdr + 28, sample_rate * 4u);
    write_u16_le(hdr + 32, 4u);
    write_u16_le(hdr + 34, 32u);
    memcpy(hdr + 36, "data", 4);
    write_u32_le(hdr + 40, data_bytes);

    if (fwrite(hdr, 1, 44, fp) != 44) {
        fclose(fp);
        return -1;
    }

    for (i = 0; i < num_frames; ++i) {
        union {
            float f;
            uint32_t u;
        } conv;
        uint8_t buf[4];
        conv.f = samples[i];
        write_u32_le(buf, conv.u);
        if (fwrite(buf, 1, 4, fp) != 4) {
            fclose(fp);
            return -1;
        }
    }

    fclose(fp);
    return 0;
}

void wav_free(WavData *wav) {
    if (wav && wav->samples) {
        free(wav->samples);
        wav->samples = NULL;
    }
}
