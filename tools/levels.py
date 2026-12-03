"""levels.py WAV MIDI_OUT [wav_start_ms]: each sound of a simulator run (tests/all.txt), measured from its note-on to the
next: peak, loudness over its first 1.5 s, and whether it still sounds at the end of its slot."""
import sys, re, numpy as np, soundfile as sf
x, sr = sf.read(sys.argv[1]); x = np.abs(x).max(1) if x.ndim > 1 else np.abs(x)
t0 = float(sys.argv[3]) if len(sys.argv) > 3 else 700.0
ons = [float(m.group(1)) for m in re.finditer(r'^(\d+) ms: 9', open(sys.argv[2]).read(), re.M)]
names = [n for b in open(sys.argv[0].replace('tools/levels.py', 'app/recipes.c')).read().split('\n{"')[1:] for n in re.findall(r'SND\("([^"]+)"', b)]
rows = []
for k, t in enumerate(ons):
    a = int((t - t0) / 1000 * sr); e = int(((ons[k + 1] if k + 1 < len(ons) else t + 4000) - t0) / 1000 * sr)
    s = x[a:e]
    if not len(s):
        continue
    pk = s.max(); rms = np.sqrt(np.mean(s[:int(1.5 * sr)] ** 2)); tail = s[-int(.25 * sr):].max()
    rows.append((k // 16, names[k] if k < len(names) else '?', pk, rms, tail))
for b, n, pk, rms, tail in rows:
    print(f'{b:2} {n:16} peak {pk:.3f} rms {rms:.4f} dB {20*np.log10(rms+1e-9):6.1f} tail {tail:.3f}')
