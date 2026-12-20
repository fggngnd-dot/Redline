#!/usr/bin/env python3
"""Bakes the MIT KEMAR head-related impulse responses into Redline's own small
file (assets/sounds/hrtf/kemar.hrtf) for the headphone mode (audio A6).

Source: MIT Media Lab KEMAR measurements (Bill Gardner and Keith Martin, 1994),
"provided without any usage restrictions"; cite the authors. The SOFA copy comes
with libmysofa (github.com/hoene/libmysofa, share/MIT_KEMAR_normal_pinna.sofa).

    git clone --depth 1 --filter=blob:none --sparse https://github.com/hoene/libmysofa
    (cd libmysofa && git sparse-checkout set share)
    pip install h5py scipy
    python3 tools/sounds/make_hrtf.py libmysofa/share/MIT_KEMAR_normal_pinna.sofa

What it does to each of the 710 directions, both ears:
  1. resample 44.1 kHz -> 48 kHz
  2. measure when the sound reaches each ear (the interaural time difference),
     which the game plays as a fractional delay
  3. diffuse-field equalise: divide out what every direction shares (the
     loudspeaker, the microphones, the ear canal), so only the head and outer
     ear are left and it sounds neutral
  4. make it minimum-phase and keep the first 32 taps (0.67 ms; 95-99% of the energy): all of the
     pinna's colour, almost none of the cost

File layout (little-endian): "RLHRTF1\\0", u32 count, u32 taps, f32 sampleRate,
then per direction f32 azimuth (deg, 0 ahead, +90 right), f32 elevation (deg,
+ up), f32 itd (s, right ear minus left), f32 left[taps], f32 right[taps].
"""
import struct
import sys
from pathlib import Path

import h5py
import numpy as np
from scipy.signal import resample_poly

RATE = 48000
TAPS = 32
NFFT = 1024


def onset(ir):
    """First sample past 10% of the peak, refined to a fraction by the rising edge."""
    a = np.abs(ir)
    thr = 0.1 * a.max()
    i = int(np.argmax(a > thr))
    if i == 0:
        return 0.0
    return i - 1 + (thr - a[i - 1]) / max(a[i] - a[i - 1], 1e-12)


def minimum_phase(mag):
    """Minimum-phase impulse response with the given magnitude (rfft bins of NFFT)."""
    logm = np.log(np.maximum(mag, 1e-6))
    cep = np.fft.irfft(logm, NFFT)
    fold = np.zeros(NFFT)
    fold[0] = cep[0]
    fold[1:NFFT // 2] = 2 * cep[1:NFFT // 2]
    fold[NFFT // 2] = cep[NFFT // 2]
    return np.fft.irfft(np.exp(np.fft.rfft(fold)), NFFT)


def main():
    src = Path(sys.argv[1])
    out = Path(__file__).resolve().parents[2] / "assets/sounds/hrtf/kemar.hrtf"
    f = h5py.File(src, "r")
    ir = np.array(f["Data.IR"], dtype=np.float64)            # (710, 2, 512): ear 0 left, 1 right
    pos = np.array(f["SourcePosition"], dtype=np.float64)    # az (deg, + to the left), el, distance
    rate = float(np.array(f["Data.SamplingRate"])[0])
    assert rate == 44100.0, rate
    ir = resample_poly(ir, 160, 147, axis=2)
    count = ir.shape[0]
    itd = np.array([(onset(ir[i, 1]) - onset(ir[i, 0])) / RATE for i in range(count)])
    spec = np.abs(np.fft.rfft(ir, NFFT, axis=2))             # (710, 2, bins)
    # Diffuse field: the power average over every direction and both ears, smoothed in 1/3 octaves.
    diffuse = np.sqrt(np.mean(spec ** 2, axis=(0, 1)))
    freqs = np.fft.rfftfreq(NFFT, 1 / RATE)
    smooth = np.empty_like(diffuse)
    for k, fr in enumerate(freqs):
        lo, hi = fr / 2 ** (1 / 6), fr * 2 ** (1 / 6)
        sel = (freqs >= lo) & (freqs <= hi)
        smooth[k] = np.sqrt(np.mean(diffuse[sel] ** 2)) if sel.any() else diffuse[k]
    # Don't boost the extremes the measurement barely had (below 150 Hz, above 18 kHz).
    eq = 1.0 / np.maximum(smooth, 1e-6)
    eq[freqs < 150] = eq[np.argmax(freqs >= 150)]
    eq[freqs > 18000] = eq[np.argmax(freqs > 18000) - 1]
    fade = 0.5 * (1 + np.cos(np.linspace(0, np.pi, 8)))
    hrir = np.zeros((count, 2, TAPS))
    for i in range(count):
        for e in range(2):
            h = minimum_phase(spec[i, e] * eq)[:TAPS].copy()
            h[-8:] *= fade
            hrir[i, e] = h
    # Level: straight ahead, at 1 kHz and around, the ears together have unit gain.
    front = int(np.argmin(np.abs(pos[:, 0]) + np.abs(pos[:, 1])))
    fspec = np.abs(np.fft.rfft(hrir[front], NFFT, axis=1))
    band = (freqs > 300) & (freqs < 3000)
    hrir /= np.sqrt(np.mean(fspec[:, band] ** 2))
    az = -pos[:, 0]
    az = (az + 180.0) % 360.0 - 180.0
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as o:
        o.write(b"RLHRTF1\0")
        o.write(struct.pack("<IIf", count, TAPS, float(RATE)))
        for i in range(count):
            o.write(struct.pack("<fff", az[i], pos[i, 1], itd[i]))
            o.write(hrir[i, 0].astype("<f4").tobytes())
            o.write(hrir[i, 1].astype("<f4").tobytes())
    right = int(np.argmin(np.abs(az - 90) + np.abs(pos[:, 1])))
    print(f"{count} directions, {TAPS} taps at {RATE} Hz -> {out} ({out.stat().st_size // 1024} KB)")
    print(f"front: az {az[front]:.0f} el {pos[front, 1]:.0f} itd {itd[front] * 1e6:.0f} us")
    print(f"right: az {az[right]:.0f} el {pos[right, 1]:.0f} itd {itd[right] * 1e6:.0f} us "
          f"(right ear first: negative)")


if __name__ == "__main__":
    main()
