"""Test loops for the LOOP device: drums at 124 BPM and a chord/arp loop at 100 BPM, two bars each."""
import sys, numpy as np, scipy.io.wavfile as w, scipy.signal as sg
FS = 44100; rng = np.random.default_rng(7); out = sys.argv[1]
def place(buf, at, x):
    for c in range(2):
        idx = (int(at) + np.arange(len(x))) % len(buf); np.add.at(buf[:, c], idx, x[:, c] if x.ndim == 2 else x)
def env(n, d): return np.exp(-np.arange(n) / (d * FS))
def drums(bpm=124, bars=2):
    b = 60 / bpm * FS; L = int(round(b * 4 * bars)); y = np.zeros((L, 2)); s = b / 4
    n = int(.32 * FS); t = np.arange(n) / FS
    kick = np.sin(2 * np.pi * (48 * t + 9 * (1 - np.exp(-t * 38)))) * env(n, .11); kick[:60] += rng.normal(0, .25, 60)
    m = int(.22 * FS); hp = lambda x, f: sg.sosfilt(sg.butter(2, f, 'hp', fs=FS, output='sos'), x)
    clap = hp(rng.normal(0, 1, m), 1100) * env(m, .05); clap[:900] *= (np.sin(np.arange(900) / 900 * np.pi * 6) > 0)
    h = int(.05 * FS); hat = hp(rng.normal(0, 1, h), 7500) * env(h, .012)
    o = int(.2 * FS); oh = hp(rng.normal(0, 1, o), 6800) * env(o, .06)
    r = int(.09 * FS); rim = np.sin(2 * np.pi * 1700 * np.arange(r) / FS) * env(r, .012)
    for q in range(4 * bars): place(y, q * b, kick * .85); place(y, q * b + 2 * s, oh * .16)
    for q in range(1, 4 * bars, 2): place(y, q * b, np.stack([clap * .22, clap * .2], 1))
    for i in range(16 * bars): place(y, i * s + (i % 2) * s * .12, np.stack([hat * .15, hat * .1], 1) * (1 if i % 4 else .6))
    for i in (3, 6, 11, 14, 19, 22, 27, 30): place(y, i * s, np.stack([rim * .1, rim * .22], 1))
    return y
def melody(bpm=100, bars=2):
    b = 60 / bpm * FS; L = int(round(b * 4 * bars)); y = np.zeros((L, 2)); s = b / 4
    f = lambda m: 440 * 2 ** ((m - 69) / 12)
    def tone(m, sec, a, d):
        t = np.arange(int(sec * FS)) / FS; x = np.zeros((len(t), 2))
        for c, det in enumerate((.9985, 1.0015)):
            for k in range(1, 7): x[:, c] += np.sin(2 * np.pi * f(m) * k * det * t + k) / k ** 1.6
        return x * (np.minimum(1, t / a) * np.exp(-np.maximum(0, t - sec * .75) / .08) * np.exp(-t / d))[:, None]
    for bar, ch in enumerate(((45, 57, 60, 64, 67), (41, 53, 57, 60, 64))):
        for m in ch: place(y, bar * 4 * b, tone(m, 4 * b / FS, .08, 3) * .09)
        for i in range(16): place(y, bar * 4 * b + i * s, tone(ch[1 + (i * 3) % 4] + 12 + 12 * (i % 5 == 0), .28, .004, .12) * .13)
    return y
for name, y in (('drums-124', drums()), ('melody-100', melody())):
    w.write(f'{out}/{name}.wav', FS, (y / np.abs(y).max() * 29000).astype(np.int16)); print(name, len(y))
