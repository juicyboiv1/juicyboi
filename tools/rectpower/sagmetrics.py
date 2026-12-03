#!/usr/bin/env python3
"""Rev3.5 power-section extras on top of tools/tone/metrics.py (docs/rectifier-power.md).
usage: sagmetrics.py label=prefix ...   (prefix-chugE.f32 etc., 48 kHz float32)
  chug hit dBFS      mean per-chug peak (1 ms env) over the 16 E2 chugs: how hard each chug lands
  LF hit dBFS        same on the 60-150 Hz band
  run droop dB       mean peak of chugs 13-15 re chugs 1-3 (sag compression building over a riff)
  chord sag dB       gallopD held chord: level 600-900 ms re 30-120 ms after it lands
"""
import sys, os, numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'tone'))
from metrics import load, band, env, db, SR
rows = []; labels = []
for arg in sys.argv[1:]:
    lab, p = arg.split('=', 1)
    c = load(p + 'chugE.f32'); g = load(p + 'gallopD.f32')
    step = int(60/160/4*SR); e = env(c, 1.0); el = env(band(c, 60, 150), 2.0)
    pk = [e[k*step:(k+1)*step].max() for k in range(16)]
    lp = [el[k*step:(k+1)*step].max() for k in range(16)]
    c0 = int(4*60/150*SR); eg = env(g, 5.0)
    m = {'chug hit dBFS': np.mean([db(v) for v in pk[1:]]), 'LF hit dBFS': np.mean([db(v) for v in lp[1:]]),
         'run droop dB': db(np.mean(pk[13:16])/np.mean(pk[1:4])),
         'chord sag dB': db(np.mean(eg[c0+int(.6*SR):c0+int(.9*SR)])/np.mean(eg[c0+int(.03*SR):c0+int(.12*SR)]))}
    rows.append(m); labels.append(lab)
print('%-22s' % 'metric' + ''.join('%12s' % l for l in labels))
for k in rows[0]:
    print('%-22s' % k + ''.join('%12.3f' % r[k] for r in rows))
