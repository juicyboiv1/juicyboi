#!/usr/bin/env python3
"""Rev3.8 pick-dynamics metrics (docs/rect-tight.md "Rev3.8") on juicyboi_fullrender output with
JB_FR_PICK=1 (<dir>/<cfg>-pickE.f32, 48 kHz): E2, four soft picks (0.05) at 0/0.3/0.6/0.9 s, four
hard picks (0.40) at 1.2..2.1 s (250 ms each), a hard pick at 2.4 s muted at 2.6 s, then soft picks at
2.62/2.70/2.85/3.10 s. Windows 5..105 ms after each pick (recovery picks: 3..53 ms).
  hard-soft dB      : mean hard-pick level re mean soft-pick level (bigger = more pick dynamics)
  hard-soft cent Hz : spectral-centroid difference hard vs soft (harmonic change with pick force)
  hard-soft HF dB   : (>1.5 kHz re total) hard minus soft
  hard-soft even/odd dB : even/odd harmonic (2..20 x E2) energy ratio, hard minus soft
  post Nms dB       : soft pick N ms after the hard pick's mute re the soft baseline (recovery)
usage: pick_dyn.py label=dir/cfg ..."""
import sys, os, numpy as np
SR = 48000
def load(p): return np.fromfile(p, np.float32).astype(np.float64)
def db(x): return 20 * np.log10(max(x, 1e-12))
def win(y, t0, a0=0.005, l=0.100): a = int((t0 + a0) * SR); return y[a:a + int(l * SR)]
def rms(x): return float(np.sqrt(np.mean(x * x)))
def spec(x):
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)), 16384)) ** 2; f = np.fft.rfftfreq(16384, 1 / SR); return f, X
def cent(x): f, X = spec(x); return float((f * X).sum() / X.sum())
def hf(x): f, X = spec(x); return 10 * np.log10(X[f > 1500].sum() / X.sum())
def evenodd(x, f0=82.41):
    f, X = spec(x); e = o = 0.0
    for k in range(2, 21):
        b = (f > f0 * k * 0.97) & (f < f0 * k * 1.03); p = X[b].sum()
        if k % 2: o += p
        else: e += p
    return 10 * np.log10(e / o)
def metrics(spec_):
    d, cfg = os.path.split(spec_); y = load(os.path.join(d, cfg + '-pickE.f32'))
    soft = [win(y, t) for t in (0.0, 0.3, 0.6, 0.9)]; hard = [win(y, t) for t in (1.2, 1.5, 1.8, 2.1)]
    sl = np.mean([db(rms(w)) for w in soft]); m = {}
    m['hard-soft dB'] = np.mean([db(rms(w)) for w in hard]) - sl
    m['hard-soft cent Hz'] = np.mean([cent(w) for w in hard]) - np.mean([cent(w) for w in soft])
    m['hard-soft HF dB'] = np.mean([hf(w) for w in hard]) - np.mean([hf(w) for w in soft])
    m['hard-soft even/odd dB'] = np.mean([evenodd(w) for w in hard]) - np.mean([evenodd(w) for w in soft])
    rs = np.mean([db(rms(win(y, t, 0.003, 0.050))) for t in (0.0, 0.3, 0.6, 0.9)])
    for t in (2.62, 2.70, 2.85, 3.10):
        m['post %3dms dB' % round((t - 2.6) * 1000)] = db(rms(win(y, t, 0.003, 0.050))) - rs
    return m
if __name__ == '__main__':
    rows = [(l, metrics(s)) for l, s in (a.split('=', 1) for a in sys.argv[1:])]
    print('%-18s' % '' + ''.join('%11s' % l[:10] for l, _ in rows))
    for k in rows[0][1]: print('%-18s' % k + ''.join('%11.2f' % r[k] for _, r in rows))
