#!/usr/bin/env python3
"""Rev3.7 Rectifier tightness metrics (docs/rect-tight.md) on juicyboi_fullrender output.
usage: rect_tight.py label=dir/cfg [label=dir/cfg ...]
Reads <dir>/<cfg>-{chugE,gallopD,openE,lick}.f32 (rev36_bands.py metrics) and, if present,
<dir>/<cfg>-palmE.f32 (JB_FR_PALM=1): E2 8ths at 140 bpm, 150 ms hold then a 5 ms mute.
Palm metrics (hits 6..17):
  palm LF decay ms : time from the mute until the 60-150 Hz envelope is 20 dB under its hit peak
  palm gap LF dB   : 60-150 Hz RMS in the muted gap re the hit (more negative = tighter)
  palm sub re dB   : <45 Hz re total over the palm riff
  palm punch dB    : 60-150 Hz first-30 ms RMS re the 30-150 ms sustain (higher = punchier)
  palm crest dB    : peak / RMS over the palm riff"""
import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rev36_bands as rb
from scipy import signal as sg
SR = rb.SR
# JB_CAB=1: run every render through a generic closed-back V30 4x12 stand-in first (no IR
# ships with the repo; FullRender's cab has no IR loaded headless): 2nd-order HP 75 Hz
# Q 0.9, +4 dB peak 110 Hz Q 1.5, +3 dB peak 2.5 kHz Q 1, 2nd-order LP 5.5 kHz Q 0.7.
# It answers "how much of a change survives a cab", it is not a cab model.
if os.environ.get('JB_CAB'):
    def _peak(f, g, q):
        A = 10 ** (g / 40); w = 2 * np.pi * f / SR; al = np.sin(w) / (2 * q)
        b = [1 + al * A, -2 * np.cos(w), 1 - al * A]; a = [1 + al / A, -2 * np.cos(w), 1 - al / A]
        return sg.tf2sos(b, a)
    def _hl(f, q, kind):
        w = 2 * np.pi * f / SR; al = np.sin(w) / (2 * q); c = np.cos(w)
        b = [(1 + c) / 2, -(1 + c), (1 + c) / 2] if kind == 'hp' else [(1 - c) / 2, 1 - c, (1 - c) / 2]
        return sg.tf2sos(b, [1 + al, -2 * c, 1 - al])
    _CAB = np.vstack([_hl(75, 0.9, 'hp'), _peak(110, 4, 1.5), _peak(2500, 3, 1.0), _hl(5500, 0.7, 'lp')])
    _load = rb.load
    rb.load = lambda p: sg.sosfilt(_CAB, _load(p))

def palm(path):
    y = rb.load(path); period = 60/140/2; hold = 0.15
    lf = rb.band(y, 60, 150); elf = rb.env(lf, 2.0); m = {}
    dec, gap, punch = [], [], []
    for h in range(6, 17):
        a = int(h * period * SR)
        mu = int((h * period + hold) * SR); e = int((h + 1) * period * SR) - 48
        pk = elf[a:mu].max(); after = elf[mu:e]; thr = pk * 10 ** (-20 / 20)
        idx = np.argmax(after < thr); dec.append(idx / SR * 1000 if after[idx] < thr else (e - mu) / SR * 1000)
        g0 = mu + int(0.012 * SR)
        gap.append(rb.db(rb.rms(lf[g0:e]) / rb.rms(lf[a:a + int(0.06 * SR)])))
        punch.append(rb.db(rb.rms(lf[a:a + int(0.03 * SR)]) / rb.rms(lf[a + int(0.03 * SR):mu])))
    seg = y[int(6 * period * SR):]
    m['palm LF decay ms'] = float(np.mean(dec)); m['palm gap LF dB'] = float(np.mean(gap))
    m['palm punch dB'] = float(np.mean(punch))
    m['palm sub re dB'] = rb.db(rb.rms(rb.band(seg, None, 45))) - rb.db(rb.rms(seg))
    m['palm 60-150 re'] = rb.db(rb.rms(rb.band(seg, 60, 150))) - rb.db(rb.rms(seg))
    m['palm crest dB'] = rb.db(np.max(np.abs(seg)) / rb.rms(seg))
    return m

def metrics(spec):
    d, cfg = os.path.split(spec); m = rb.metrics(d, cfg)
    tot = m['level dBFS']
    m['bite 1.5-4k re'] = m['1.5-4k'] - tot; m['60-150 re'] = m['60-150'] - tot
    p = os.path.join(d, cfg + '-palmE.f32')
    if os.path.exists(p): m.update(palm(p))
    return m

if __name__ == '__main__':
    cols = [a.split('=', 1) for a in sys.argv[1:]]
    rows = [(lab, metrics(s)) for lab, s in cols]
    keys = [k for k in rows[0][1] if all(k in r for _, r in rows)]
    print('%-18s' % '' + ''.join('%11s' % lab[:10] for lab, _ in rows))
    for k in keys:
        print('%-18s' % k + ''.join('%11.2f' % r[k] for _, r in rows))
