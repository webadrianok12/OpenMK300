#ifndef WAV_IO_H
#define WAV_IO_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t sample_rate;
    uint16_t channels;
    size_t num_frames;
    float *samples; /* mono float32 */
} WavData;

int wav_read_mono_f32(const char *path, WavData *out);
int wav_write_mono_f32(const char *path, uint32_t sample_rate, const float *samples, size_t num_frames);
void wav_free(WavData *wav);

#endif /* WAV_IO_H */
