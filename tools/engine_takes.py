# Levels and encodes what engine_synth.cpp wrote, and writes src/audio/engine_takes.h (where each take sits in its file).
#   python3 tools/engine_takes.py <dir engine_synth wrote to>
# The balance above the firing note is pulled part of the way towards that of real engines, measured from the
# Internet Archive recordings named in data/sounds/CREDITS.txt.
import sys,subprocess,os
import numpy as np
D=sys.argv[1]; ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); SR=44100; GUARD=2048
HZ=np.array([350,700,1400,2800,5600,11000])
LIKE={'four':[-7,-9,-13,-19,-25,-35],'cab':[-6,-9,-14,-20,-27,-37],'six':[-7,-12,-18,-25,-32,-42],'v8':[-7,-10,-17,-25,-32,-41],'cruiser':[-7,-10,-16,-23,-30,-39],'truck':[-8,-13,-20,-28,-36,-45],'sports':[-6,-8,-13,-18,-24,-33],'van':[-6,-7,-11,-17,-24,-34],'diesel':[-6,-10,-15,-22,-29,-39]} # dB in the octave, of the whole
CYL={'four':4,'cab':6,'six':6,'v8':8,'cruiser':8,'truck':8,'sports':8,'van':4,'diesel':6}; UNEVEN={'v8':.16,'truck':.16,'cruiser':.11,'cab':.09}
LOW={'truck':5,'diesel':4,'v8':2,'six':2,'cruiser':1,'four':-1,'sports':-2} # weight below 120 Hz, dB
def shape(x,like,cycles,cyl,uneven,low):
    n=len(x); X=np.fft.rfft(x-x.mean()); f=np.fft.rfftfreq(n,1/SR); P=np.abs(X)**2; tot=P[f>20].sum()
    have=np.array([10*np.log10(P[(f>=h/2**.5)&(f<h*2**.5)].sum()/tot+1e-9) for h in HZ])
    fix=np.clip((np.array(like)-have)*.7,-14,6); g=np.interp(np.log(np.maximum(f,1)),np.log(HZ),fix); g[f<HZ[0]]=np.interp(np.log(np.maximum(f[f<HZ[0]],1)),np.log([120,HZ[0]]),[low,fix[0]])
    X*=10**(g/20)*np.where(f>0,(f/40)**3/np.sqrt(1+(f/40)**6),0)
    # nothing above the first few beats may stand out as a whistle: hold each engine order to a tenth of the whole
    for _ in range(3):
        P=np.abs(X)**2; tot=P.sum()
        for h in range(1,60):
            a,b=cycles*h-cycles//2,cycles*h+cycles//2+1
            most=.10 if f[cycles*h]>300 else 1 if h%cyl==0 else uneven # and no one cylinder may drown the rest
            if b<len(X): X[a:b]*=min(1,(most*tot/P[a:b].sum())**.5)
    return np.fft.irfft(X,n)
rows={}
for l in open(D+'/takes.txt'): k,r,c,n=l.split(); rows.setdefault(k,[]).append((float(r),int(c),int(n)))
out=['// Written by tools/engine_takes.py. Every take is a whole number of engine cycles, starting at the same crank angle.','#pragma once','struct EngineTake { float rpm; int cycles, frames, on, off; }; // where the pulling and the coasting version start','constexpr int ENGINE_TAKES_MAX = %d;'%max(map(len,rows.values())),'constexpr EngineTake ENGINE_TAKES[][ENGINE_TAKES_MAX] = {']
for k,ts in rows.items():
    d=np.fromfile(f'{D}/{k}.f32',np.float32).astype(float); o=0; at=0; parts=[]; ent=[]
    for r,c,n in ts:
        pos=[]
        for load in (1,0):
            x=shape(d[o:o+n],np.array(LIKE[k])-(0 if load else np.array([0,1,3,5,6,7])),c,CYL[k],UNEVEN.get(k,.05),LOW.get(k,0)); o+=n
            x*=.15/np.sqrt((x**2).mean()); x=np.where(np.abs(x)>.45,np.sign(x)*(.45+.5*np.tanh((np.abs(x)-.45)/.5)),x)
            parts.append(np.concatenate([x[-GUARD:],x,x[:GUARD]])); pos.append(at+GUARD); at+=n+2*GUARD
        ent.append('{%.3ff, %d, %d, %d, %d}'%(r,c,n,*pos))
    y=np.concatenate(parts).astype(np.float32); o2=f'{ROOT}/data/sounds/engine_{k}.ogg'
    subprocess.run(['ffmpeg','-v','error','-y','-f','f32le','-ar',str(SR),'-ac','1','-i','-','-c:a','libvorbis','-q:a','4','-map_metadata','-1','-fflags','+bitexact','-flags:a','+bitexact',o2],input=y.tobytes(),check=True)
    out.append('    {'+', '.join(ent)+'},'); print(k,len(ts),'takes',round(len(y)/SR,1),'s peak %.2f'%np.abs(y).max(),os.path.getsize(o2)//1024,'KB'); y.tofile(f'{D}/{k}_eq.f32')
out+=['};','constexpr int ENGINE_TAKE_COUNT[] = {'+', '.join(str(len(t)) for t in rows.values())+'};','']
open(ROOT+'/src/audio/engine_takes.h','w').write('\n'.join(out))
