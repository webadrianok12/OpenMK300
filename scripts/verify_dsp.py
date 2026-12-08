#!/usr/bin/env python3
"""Validador deterministico de audio para o loop autonomo do core-dsp."""
import json
import sys
import numpy as np
from scipy.io import wavfile
from scipy.signal import correlate


def load_mono_f32(path: str):
    sr, data = wavfile.read(path)
    if data.ndim > 1:
        data = data[:, 0]
    if np.issubdtype(data.dtype, np.integer):
        data = data.astype(np.float32) / np.iinfo(data.dtype).max
    else:
        data = data.astype(np.float32)
    return sr, data


def estimate_f0_autocorr(sig: np.ndarray, sr: int, fmin: float = 20.0, fmax: float = 400.0) -> float:
    n = len(sig)
    chunk = sig[int(n * 0.25): int(n * 0.75)]
    chunk = chunk - np.mean(chunk)
    if np.max(np.abs(chunk)) < 1e-4:
        return 0.0
    corr = correlate(chunk, chunk, mode="full")[len(chunk) - 1:]
    min_lag = max(1, int(sr / fmax))
    max_lag = min(len(corr) - 1, int(sr / fmin))
    if max_lag <= min_lag:
        return 0.0
    peak_lag = min_lag + int(np.argmax(corr[min_lag:max_lag]))
    return float(sr / peak_lag)


def estimate_envelope_latency_ms(dry: np.ndarray, wet: np.ndarray, sr: int) -> float:
    win = max(1, int(sr * 0.002))  # janela 2ms
    kernel = np.ones(win, dtype=np.float32) / win
    env_dry = np.convolve(np.abs(dry), kernel, mode="same")
    env_wet = np.convolve(np.abs(wet), kernel, mode="same")
    corr = correlate(env_wet, env_dry, mode="full")
    lag = int(np.argmax(corr) - (len(env_dry) - 1))
    return float(max(0, lag) * 1000.0 / sr)


def main():
    if len(sys.argv) < 4:
        print("Uso: verify_dsp.py <dry.wav> <wet.wav> <mode: passthrough|chain|gate|comp|octaver|pitch_up>")
        sys.exit(2)

    dry_path, wet_path, mode = sys.argv[1], sys.argv[2], sys.argv[3]
    sr_d, dry = load_mono_f32(dry_path)
    sr_w, wet = load_mono_f32(wet_path)

    errors = []
    if sr_d != 48000 or sr_w != 48000:
        errors.append(f"Sample rate invalido: dry={sr_d}, wet={sr_w} (esperado 48000)")

    has_nan_inf = bool(not np.all(np.isfinite(wet)))
    peak = float(np.max(np.abs(wet))) if not has_nan_inf else 999.0
    rms_dry = float(np.sqrt(np.mean(dry ** 2)))
    rms_wet = float(np.sqrt(np.mean(wet ** 2))) if not has_nan_inf else 0.0

    if has_nan_inf:
        errors.append("Saida contem NaN ou Inf")
    if peak > 0.99:
        errors.append(f"Clipping detectado: peak={peak:.4f} > 0.99")
    if rms_wet < 1e-4:
        errors.append(f"Saida silenciosa: rms={rms_wet:.6f}")

    latency_ms = estimate_envelope_latency_ms(dry, wet, sr_w)
    f0_dry = estimate_f0_autocorr(dry, sr_d)
    f0_wet = estimate_f0_autocorr(wet, sr_w)
    ratio = (f0_wet / f0_dry) if f0_dry > 0 else 0.0

    if mode == "passthrough":
        min_len = min(len(dry), len(wet))
        max_diff = float(np.max(np.abs(dry[:min_len] - wet[:min_len])))
        if max_diff > 1e-4:
            errors.append(f"Passthrough alterou sinal: max_diff={max_diff:.6f}")

    elif mode == "gate":
        # Primeiros 300ms da fixture bass_test.wav sao piso de ruido baixo
        head = int(sr_w * 0.3)
        rms_head_dry = float(np.sqrt(np.mean(dry[:head] ** 2)))
        rms_head_wet = float(np.sqrt(np.mean(wet[:head] ** 2)))
        if rms_head_dry > 1e-5 and rms_head_wet > rms_head_dry * 0.5:
            errors.append(f"Gate nao atenuou silencio inicial: dry={rms_head_dry:.5f}, wet={rms_head_wet:.5f}")

    elif mode == "comp":
        crest_dry = float(np.max(np.abs(dry)) / (rms_dry + 1e-9))
        crest_wet = float(peak / (rms_wet + 1e-9))
        if crest_wet >= crest_dry:
            errors.append(f"Compressor nao reduziu crest factor: dry={crest_dry:.2f}, wet={crest_wet:.2f}")

    elif mode == "octaver":
        if latency_ms > 3.0:
            errors.append(f"Latencia alta no SubOctaver: {latency_ms:.2f} ms > 3.0 ms")
        if not (0.48 <= ratio <= 0.52):
            errors.append(
                f"Tracking fora de 1 oitava abaixo: f0_dry={f0_dry:.1f}Hz, f0_wet={f0_wet:.1f}Hz, ratio={ratio:.3f}"
            )

    elif mode == "pitch_up":
        if not (1.92 <= ratio <= 2.08):
            errors.append(
                f"Tracking fora de +1 oitava: f0_dry={f0_dry:.1f}Hz, f0_wet={f0_wet:.1f}Hz, ratio={ratio:.3f}"
            )

    report = {
        "mode": mode,
        "pass": len(errors) == 0,
        "peak": round(peak, 4),
        "rms_dry": round(rms_dry, 5),
        "rms_wet": round(rms_wet, 5),
        "latency_ms": round(latency_ms, 2),
        "f0_dry_hz": round(f0_dry, 2),
        "f0_wet_hz": round(f0_wet, 2),
        "f0_ratio": round(ratio, 3),
        "errors": errors,
    }
    print(json.dumps(report, indent=2))
    sys.exit(0 if report["pass"] else 1)


if __name__ == "__main__":
    main()
