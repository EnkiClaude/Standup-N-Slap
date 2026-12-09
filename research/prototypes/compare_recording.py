"""Compare a real double-bass recording with the prototype string models.

  python research/prototypes/compare_recording.py <audio> --note-start 3.5 --note-end 5.3 --f0 54.8 [--fit]

Measures, for one isolated note: f0, inharmonicity B, partial levels (50–600 ms),
early/late partial T60, attack click level (2–10 kHz, first 30 ms re note), pitch glide.
--fit grid-searches pluck position, release time and the T60(f) curve of the modal core
so its mic output matches the recording's partial levels.
"""
import sys

import numpy as np
import soundfile as sf
from scipy import signal


def analyse(x, fs, f0_guess, label, tmax=1.6, verbose=True):
    # onset = max rise of 2 ms envelope
    env = np.convolve(np.abs(x), np.ones(int(0.002*fs))/int(0.002*fs), 'same')
    d = np.diff(env); i_on = int(np.argmax(d)); 
    i_on = max(0, i_on - int(0.003*fs))
    x = x[i_on:i_on+int(tmax*fs)]
    w = x[int(0.05*fs):int(0.6*fs)]; N=len(w); Z=32*N
    X = np.abs(np.fft.rfft(w*np.hanning(N), Z)); f = np.fft.rfftfreq(Z,1/fs)
    fn=[]; amps=[]
    for n in range(1,21):
        sel=(f>n*f0_guess*0.985-2)&(f<n*f0_guess*1.015+2); i=np.argmax(X[sel]); fn.append(f[sel][i]); amps.append(20*np.log10(X[sel][i]))
    fn=np.array(fn); amps=np.array(amps); n=np.arange(1,21); good=amps>amps.max()-50
    sol,*_=np.linalg.lstsq(np.vstack([n[good]**2,np.ones(good.sum())]).T,(fn[good]/n[good])**2,rcond=None)
    F0=np.sqrt(sol[1]); B=sol[0]/sol[1]
    hop=256; win=4096
    frames=np.lib.stride_tricks.sliding_window_view(x,win)[::hop]; tt=(np.arange(len(frames))*hop+win/2)/fs
    S=np.abs(np.fft.rfft(frames*np.hanning(win),8*win,axis=1)); ff=np.fft.rfftfreq(8*win,1/fs)
    t60={}
    for k in [1,2,3,4,6,8,12]:
        fk=k*F0*np.sqrt(1+B*k*k); sel=(ff>fk-3)&(ff<fk+3); e=20*np.log10(S[:,sel].max(1)+1e-12)
        def slope(t0,t1):
            m=(tt>=t0)&(tt<=t1); p=np.polyfit(tt[m],e[m],1); return -60/p[0] if p[0]<0 else float('inf')
        t60[k]=(slope(0.08,0.35),slope(0.4,min(1.2,tmax-0.1)))
    # attack: broadband transient energy 2-10k in first 30ms vs note rms 0-300ms
    sos=signal.butter(4,[2000,10000],btype='bandpass',fs=fs,output='sos'); hb=signal.sosfilt(sos,x)
    click=np.sqrt(np.mean(hb[:int(0.03*fs)]**2)); note=np.sqrt(np.mean(x[:int(0.3*fs)]**2))
    # glide
    gl=[]
    for t0 in [0.015,0.05,0.1,0.2,0.4,0.7]:
        w=x[int(t0*fs):int((t0+0.1)*fs)]; Nw=len(w); Zw=64*Nw
        Xw=np.abs(np.fft.rfft(w*np.hanning(Nw),Zw)); fw=np.fft.rfftfreq(Zw,1/fs); est=[]
        for k in (2,3,4):
            fk=k*F0*np.sqrt(1+B*k*k); sel=(fw>fk*0.985)&(fw<fk*1.015); est.append(fw[sel][np.argmax(Xw[sel])]/(k*np.sqrt(1+B*k*k)))
        gl.append(1200*np.log2(np.median(est)/F0))
    if verbose:
        print(f"[{label}] f0={F0:.2f}Hz B={B:.1e} partials(dB n1..10)=" + " ".join(f"{a-amps.max():.0f}" for a in amps[:10]))
        print(f"   T60 early/late: " + "  ".join(f"n{k}:{a:.1f}/{b:.1f}" for k,(a,b) in t60.items()))
        print(f"   attack click(2-10k,30ms) re note = {20*np.log10(click/note):.1f} dB; glide cents at 15,50,100,200,400,700 ms: " + " ".join(f"{g:+.0f}" for g in gl))
    return dict(f0=F0,B=B,amps=amps-amps.max(),t60=t60,click_db=20*np.log10(click/note),glide=gl)


def fit_modal(target_amps, string="A", seconds=1.0):
    import dataclasses
    import itertools
    from pathlib import Path
    sys.path.insert(0, str(Path(__file__).parent))
    import modal_core
    from common import STEEL, StringSetup, mic_model, pizz, to_output_rate
    res = []
    for t0, fc, p, pos, rel in itertools.product((4.0, 6.0), (100, 160, 250), (1.2, 1.8),
                                                 (0.20, 0.26, 0.32, 0.40), (0.002, 0.005, 0.009)):
        mat = dataclasses.replace(STEEL, name="fit", t60_dc=t0, t60_fc=fc, t60_p=p)
        s = StringSetup(string, 0, mat)
        e = pizz(0.7)
        e.position, e.width, e.release_time = pos, 0.04, rel
        o = modal_core.simulate(s, e, seconds, collision=False)
        m = to_output_rate(mic_model(o), o.fs, 48000)
        R = analyse(m, 48000, s.f0, "", tmax=0.95, verbose=False)["amps"][:10]
        err = float(np.sqrt(np.mean((np.maximum(R, -70) - np.maximum(target_amps, -70)) ** 2)))
        res.append((err, dict(t60_dc=t0, t60_fc=fc, t60_p=p, position=pos, release_time=rel), R))
    res.sort(key=lambda r: r[0])
    return res


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("audio")
    ap.add_argument("--note-start", type=float, required=True)
    ap.add_argument("--note-end", type=float, required=True)
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--string", default="A")
    ap.add_argument("--fit", action="store_true")
    a = ap.parse_args()
    y, fs = sf.read(a.audio)
    if y.ndim > 1:
        y = y.mean(axis=1)
    r = analyse(y[int(a.note_start * fs):int(a.note_end * fs)], fs, a.f0, a.audio)
    if a.fit:
        for err, params, R in fit_modal(r["amps"][:10], a.string)[:5]:
            print(f"fit err {err:4.1f} dB {params}: " + " ".join(f"{v:.0f}" for v in R))
