#!/usr/bin/env python3
# Zenys OS - звукът при стартиране (собствен, синтезиран тук): мек звънлив акорд, който изгрява
# заедно с логото. Употреба: python3 tools/make-boot-sound.py
# Записва: includes.chroot/usr/share/sounds/zenys/startup.wav (48 kHz, стерео, ~2.8 s)
import os, wave
import numpy as np

SR = 48000
DUR = 2.8
t = np.arange(int(SR * DUR)) / SR
L = np.zeros_like(t); R = np.zeros_like(t)

def bell(f, start, amp, pan):
    """звънлив тон: основен тон + нехармонични обертонове с различно затихване"""
    n = t - start
    on = n >= 0
    n = np.where(on, n, 0)
    att = np.clip(n / 0.012, 0, 1)
    s = (np.sin(2*np.pi*f*n) * np.exp(-n*2.2)
         + 0.35*np.sin(2*np.pi*f*2.0*n) * np.exp(-n*4.0)
         + 0.12*np.sin(2*np.pi*f*3.01*n) * np.exp(-n*7.0)
         + 0.05*np.sin(2*np.pi*f*4.2*n) * np.exp(-n*11.0))
    s = s * att * on * amp
    return s * (1 - pan) , s * pan

# изгряващ акорд (Cmaj9): C5 E5 G5 B5 D6, после високото E6 като искра
notes = [(523.25, 0.00, .55, .35), (659.25, 0.11, .45, .60), (783.99, 0.22, .42, .40),
         (987.77, 0.33, .36, .65), (1174.66, 0.46, .30, .45), (1318.51, 0.70, .22, .55)]
for f, st, a, p in notes:
    l, r = bell(f, st, a, p); L += l; R += r

# топъл фон: C3 + G3, плавно се надига и затихва
pad_env = np.clip(t/0.6, 0, 1) * np.exp(-np.maximum(t-0.6, 0)*1.3)
for f, a in [(130.81, .22), (196.0, .16), (261.63, .10)]:
    v = np.sin(2*np.pi*f*t + 0.3*np.sin(2*np.pi*0.7*t)) * a * pad_env
    L += v; R += v

# лек ехо-простор (няколко закъснения)
def space(x, taps=((0.083, .30), (0.131, .22), (0.197, .15), (0.271, .10))):
    y = x.copy()
    for d, g in taps:
        k = int(d*SR); y[k:] += x[:-k] * g
    return y
L, R = space(L), space(R)

# плавен край и нормализиране (до -3 dB, не силно)
fade = np.ones_like(t); fl = int(0.5*SR); fade[-fl:] = np.linspace(1, 0, fl)**2
st = np.stack([L*fade, R*fade], axis=1)
st = st / np.max(np.abs(st)) * 0.70
pcm = (st * 32767).astype('<i2')

out = os.path.join(os.path.dirname(__file__), '..', 'includes.chroot/usr/share/sounds/zenys/startup.wav')
os.makedirs(os.path.dirname(out), exist_ok=True)
with wave.open(out, 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
print(out, os.path.getsize(out), 'bytes')
