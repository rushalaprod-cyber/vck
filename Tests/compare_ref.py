#!/usr/bin/env python3
"""Compare deux rendus de reference (vckRender) preset par preset.
Affiche : ecart RMS de la difference (dB sous le signal), ecart de niveau RMS, ecart de crete,
et ecart spectral moyen par tiers d'octave (dB). Sans dependance (wave + struct + cmath)."""
import sys, os, wave, struct, math, cmath

def read(path):
    with wave.open(path, 'rb') as w:
        n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
        raw = w.readframes(n)
    # WAV 32 bits flottants (format 3) : le module wave refuse parfois ; lecture directe
    return raw, ch, sw

def read_float_wav(path):
    data = open(path, 'rb').read()
    pos = 12; fmt = None; samples = None; ch = 2
    while pos < len(data):
        cid = data[pos:pos+4]; size = struct.unpack('<I', data[pos+4:pos+8])[0]
        body = data[pos+8:pos+8+size]
        if cid == b'fmt ': fmt, ch = struct.unpack('<HH', body[:4])
        if cid == b'data':
            if fmt == 3: samples = struct.unpack('<%df' % (len(body)//4), body)
            else: samples = [x / 2147483648.0 for x in struct.unpack('<%di' % (len(body)//4), body)]
        pos += 8 + size + (size & 1)
    L = samples[0::ch]; R = samples[1::ch] if ch > 1 else L
    return L, R

def rms(x): return math.sqrt(sum(v*v for v in x) / max(1, len(x)) + 1e-30)
def db(x): return 20*math.log10(max(x, 1e-12))

def bands(x, fs=48000.0, N=4096):
    # moyenne de spectres (fenetre de Hann) puis energie par tiers d'octave 100 Hz - 12 kHz
    import array
    acc = [0.0]*(N//2)
    win = [0.5-0.5*math.cos(2*math.pi*i/N) for i in range(N)]
    frames = 0
    for start in range(int(fs), len(x)-N, N*4):
        seg = [x[start+i]*win[i] for i in range(N)]
        spec = fft(seg)
        for k in range(N//2): acc[k] += abs(spec[k])**2
        frames += 1
    out = []
    f = 100.0
    while f < 12000:
        lo, hi = f/2**(1/6), f*2**(1/6)
        e = sum(acc[k] for k in range(int(lo/fs*N), int(hi/fs*N)+1)) / max(1, frames) + 1e-20
        out.append(10*math.log10(e)); f *= 2**(1/3)
    return out

def fft(a):
    n = len(a)
    if n == 1: return [complex(a[0])]
    even, odd = fft(a[0::2]), fft(a[1::2])
    t = [cmath.exp(-2j*math.pi*k/n)*odd[k] for k in range(n//2)]
    return [even[k]+t[k] for k in range(n//2)] + [even[k]-t[k] for k in range(n//2)]

def main(a, b, names=None):
    files = sorted(f for f in os.listdir(a) if f.endswith('.wav'))
    print('%-4s %-28s %10s %9s %9s %9s' % ('#', 'preset', 'diff/sig', 'd.rms', 'd.crete', 'd.spectre'))
    for f in files:
        La, Ra = read_float_wav(os.path.join(a, f)); Lb, Rb = read_float_wav(os.path.join(b, f))
        n = min(len(La), len(Lb))
        sig = rms(La[:n] + Ra[:n]); dif = rms([La[i]-Lb[i] for i in range(n)] + [Ra[i]-Rb[i] for i in range(n)])
        pa = max(max(map(abs, La[:n])), max(map(abs, Ra[:n]))); pb = max(max(map(abs, Lb[:n])), max(map(abs, Rb[:n])))
        ba = bands([(La[i]+Ra[i])*0.5 for i in range(n)]); bb = bands([(Lb[i]+Rb[i])*0.5 for i in range(n)])
        spec = sum(abs(x-y) for x, y in zip(ba, bb)) / len(ba)
        nm = names.get(f[:2], '') if names else ''
        print('%-4s %-28s %8.1f dB %+7.2f dB %+7.2f dB %7.2f dB' % (f[:2], nm[:28], db(dif)-db(sig), db(rms(Lb[:n]+Rb[:n]))-db(sig), db(pb)-db(pa), spec))

if __name__ == '__main__':
    names = {}
    if len(sys.argv) > 3:
        for line in open(sys.argv[3], encoding='utf-8'):
            if line[:2].isdigit(): names[line[:2]] = line[3:].strip()
    main(sys.argv[1], sys.argv[2], names)
