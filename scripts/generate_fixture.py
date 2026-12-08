#!/usr/bin/env python3
"""Gera fixture sintetica de contrabaixo (48kHz, mono, float32) para bootstrap do loop DSP."""
import os
import numpy as np
from scipy.io import wavfile

SR = 48000


def synth_bass_note(freq_hz: float, dur_s: float) -> np.ndarray:
    t = np.arange(int(SR * dur_s), dtype=np.float32) / SR
    # Fundamental forte + harmonicos tipicos de contrabaixo com decay realista
    sig = (
        0.65 * np.sin(2.0 * np.pi * freq_hz * t)
        + 0.25 * np.sin(2.0 * np.pi * 2.0 * freq_hz * t) * np.exp(-1.5 * t)
        + 0.12 * np.sin(2.0 * np.pi * 3.0 * freq_hz * t) * np.exp(-3.0 * t)
        + 0.05 * np.sin(2.0 * np.pi * 4.0 * freq_hz * t) * np.exp(-5.0 * t)
    )
    attack = np.minimum(1.0, t / 0.008)
    decay = np.exp(-0.6 * t)
    release_n = int(0.03 * SR)
    env = attack * decay
    env[-release_n:] *= np.linspace(1.0, 0.0, release_n, dtype=np.float32)
    return (sig * env * 0.75).astype(np.float32)


def main():
    os.makedirs("fixtures", exist_ok=True)
    # 1) Nota estavel A1 (55 Hz) para teste preciso de tracking de oitava e pitch
    note_a1 = synth_bass_note(55.0, 2.5)
    wavfile.write("fixtures/bass_a1_55hz.wav", SR, note_a1)

    # 2) Sequencia E1 (41.2 Hz) -> silencio -> A1 (55 Hz) -> silencio -> D2 (73.4 Hz)
    silence = np.zeros(int(SR * 0.4), dtype=np.float32)
    noise_floor = (np.random.default_rng(42).normal(0.0, 0.002, len(silence))).astype(np.float32)
    seq = np.concatenate([
        noise_floor,
        synth_bass_note(41.203, 2.0),
        noise_floor,
        synth_bass_note(55.0, 2.0),
        noise_floor,
        synth_bass_note(73.416, 2.0),
        noise_floor,
    ])
    wavfile.write("fixtures/bass_test.wav", SR, seq)
    print("Fixtures geradas: fixtures/bass_a1_55hz.wav e fixtures/bass_test.wav (48kHz, mono, f32)")


if __name__ == "__main__":
    main()
