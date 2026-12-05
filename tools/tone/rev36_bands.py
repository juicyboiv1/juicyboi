#!/usr/bin/env python3
"""Rev3.6 (back to Rev2.4) A/B metrics on juicyboi_fullrender output (docs/rev3.6-back-to-rev2.md).
usage: rev36_bands.py <cfg> label=dir [label=dir ...]
Reads <dir>/<cfg>-{chugE,gallopD,openE,lick}.f32 (48 kHz, cab off).
Bands are absolute dBFS RMS over all four signals concatenated (chugs, gallop, open E, lick).
attack / LF tail / crest come from the chug + gallop riff (tools/tone/metrics.py definitions)."""
import sys, os, numpy as np
from scipy import signal
SR = int(os.environ.get("JB_SR", "48000"))
BANDS = [('<45', None, 45), ('60-150', 60, 150), ('150-500', 150, 500), ('500-1.5k', 500, 1500),
         ('1.5-4k', 1500, 4000), ('4-6k', 4000, 6000), ('6-10k', 6000, 10000)]

def load(p): return np.fromfile(p, dtype=np.float32).astype(float)
def db(x): return 20*np.log10(max(x, 1e-12))
def rms(x): return np.sqrt(np.mean(x**2))
def band(y, lo, hi):
    if lo is None: sos = signal.butter(4, hi/(SR/2), output='sos')
    elif hi is None: sos = signal.butter(4, lo/(SR/2), 'high', output='sos')
    else: sos = signal.butter(4, [lo/(SR/2), hi/(SR/2)], 'band', output='sos')
    return signal.sosfiltfilt(sos, y)
def env(y, ms=1.0):
    n = max(1, int(ms*SR/1000)); return np.sqrt(np.convolve(y**2, np.ones(n)/n, 'same'))
def centroid(y):
    f, p = signal.welch(y, SR, nperseg=8192); return float(np.sum(f*p)/np.sum(p))

def metrics(d, cfg):
    g = lambda s: load(os.path.join(d, '%s-%s.f32' % (cfg, s)))
    c, ga, o, l = g('chugE'), g('gallopD'), g('openE'), g('lick')
    allx = np.concatenate([c, ga, o, l]); riff = np.concatenate([c[:int(1.5*SR)], ga])
    m = {'level dBFS': db(rms(allx))}
    for name, lo, hi in BANDS: m[name] = db(rms(band(allx, lo, hi)))
    m['centroid Hz'] = centroid(allx)
    m['lick centroid Hz'] = centroid(l)
    m['crest dB'] = db(np.max(np.abs(riff))/rms(riff))
    m['peak dBFS'] = db(np.max(np.abs(allx)))
    step = int(60/160/4*SR); e = env(c, 1.0); elf = env(band(c, 60, 150), 2.0); att = []
    for k in range(1, 16):
        seg = e[k*step:(k+1)*step]; att.append(np.argmax(seg >= 0.9*seg.max())/SR*1000)
    m['attack ms'] = float(np.mean(att))
    t0 = int(1.5*SR); base = elf[t0-step:t0].max(); after = elf[t0:]; thr = base*10**(-40/20)
    idx = np.argmax(after < thr); m['LF tail -40 ms'] = idx/SR*1000 if after[idx] < thr else 1500.0
    return m

if __name__ == '__main__':
    cfg = sys.argv[1]; cols = [a.split('=', 1) for a in sys.argv[2:]]
    rows = [(lab, metrics(d, cfg)) for lab, d in cols]
    keys = list(rows[0][1].keys())
    print('%-18s' % cfg + ''.join('%12s' % lab for lab, _ in rows) + ''.join('%12s' % ('d ' + lab) for lab, _ in rows[1:]))
    for k in keys:
        print('%-18s' % k + ''.join('%12.2f' % r[k] for _, r in rows) + ''.join('%12.2f' % (r[k]-rows[0][1][k]) for _, r in rows[1:]))
