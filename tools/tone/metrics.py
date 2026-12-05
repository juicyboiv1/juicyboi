#!/usr/bin/env python3
"""Tone A/B metrics for juicyboi renders (docs/tone-tight.md).
usage: metrics.py <dir-with-chugE/gallopD/openE.f32 or prefix> [label]
A prefix like renders/rev24/lead7- reads lead7-chugE.f32 etc."""
import sys, os, numpy as np
from scipy import signal
SR = 48000

def load(p):
    return np.fromfile(p, dtype=np.float32).astype(float)

def band(y, lo, hi):
    if lo is None: sos = signal.butter(4, hi/(SR/2), output='sos')
    elif hi is None: sos = signal.butter(4, lo/(SR/2), 'high', output='sos')
    else: sos = signal.butter(4, [lo/(SR/2), hi/(SR/2)], 'band', output='sos')
    return signal.sosfiltfilt(sos, y)

def db(x): return 20*np.log10(max(x, 1e-12))
def rms(x): return np.sqrt(np.mean(x**2))

def env(y, ms=1.0):
    n = max(1, int(ms*SR/1000)); k = np.ones(n)/n
    return np.sqrt(np.convolve(y**2, k, 'same'))

def metrics(path_of):
    m = {}
    c = load(path_of('chugE')); g = load(path_of('gallopD')); o = load(path_of('openE'))
    allc = np.concatenate([c[:int(1.5*SR)], g])
    tot = rms(allc)
    m['level dBFS'] = db(tot)
    m['LF 60-150 dB'] = db(rms(band(allc, 60, 150)))
    m['LF re total'] = m['LF 60-150 dB'] - m['level dBFS']
    m['sub<45 re total'] = db(rms(band(allc, None, 45))) - m['level dBFS']
    m['low-mid 200-500 re'] = db(rms(band(allc, 200, 500))) - m['level dBFS']
    m['bite 1.5-4k re'] = db(rms(band(allc, 1500, 4000))) - m['level dBFS']
    m['fizz 6-10k re'] = db(rms(band(allc, 6000, 10000))) - m['level dBFS']
    # per-chug dynamics (16 chugs, 93.75 ms apart)
    step = int(60/160/4*SR); e = env(c, 1.0); elf = env(band(c, 60, 150), 2.0)
    att, gap, d30, punch = [], [], [], []
    for k in range(1, 16):
        a = k*step; seg = e[a:a+step]; pk = seg.max(); ip = seg.argmax()
        i90 = np.argmax(seg >= 0.9*pk); att.append(i90/SR*1000)
        gap.append(db(np.mean(seg[int(0.75*step):])/pk))
        d30.append(db(seg[min(len(seg)-1, int(0.03*SR))]/pk))
        sl = elf[a:a+step]; punch.append(db(sl[:int(0.012*SR)].max()/(np.mean(sl[int(0.04*SR):int(0.08*SR)])+1e-12)))
    m['attack to 90% ms'] = float(np.mean(att))
    m['level @30ms re peak dB'] = float(np.mean(d30))
    m['palm gap re peak dB'] = float(np.mean(gap))
    m['LF punch (peak/sustain) dB'] = float(np.mean(punch))
    # LF tail after the last chug (1.5 s): time for the 60-150 Hz envelope to fall 40 dB
    t0 = int(1.5*SR); base = elf[t0-step:t0].max(); after = elf[t0:]
    idx = np.argmax(after < base*10**(-40/20)); m['LF tail -40 dB ms'] = idx/SR*1000 if after[idx] < base*10**(-40/20) else 1500.0
    # crest factor (compression) and sag/bloom on the open E: level 300-500 ms re 20-60 ms
    m['crest dB'] = db(np.max(np.abs(allc))/tot)
    eo = env(o, 5.0); m['open E bloom dB'] = db(np.mean(eo[int(.3*SR):int(.5*SR)])/np.mean(eo[int(.02*SR):int(.06*SR)]))
    # DC / subsonic thump at chug onsets
    m['DC mean'] = float(np.mean(allc))
    return m

if __name__ == '__main__':
    labels = []; rows = []
    for arg in sys.argv[1:]:
        lab, p = (arg.split('=', 1) + [None])[:2] if '=' in arg else (arg, arg)
        pf = (lambda s, p=p: os.path.join(p, s + '.f32')) if os.path.isdir(p) else (lambda s, p=p: p + s + '.f32')
        labels.append(lab); rows.append(metrics(pf))
    keys = list(rows[0].keys())
    print('%-28s' % 'metric' + ''.join('%14s' % l[-14:] for l in labels))
    for k in keys:
        print('%-28s' % k + ''.join('%14.3f' % r[k] for r in rows))
