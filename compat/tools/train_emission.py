"""Обучение распознавания свечения по палитрам BSP30. Имена служат только слабой разметкой."""
from pathlib import Path
import argparse
import struct
import numpy as np

def samples(folder):
    """Извлекает уникальные палитры и гистограммы из установленных карт."""
    seen=set()
    for path in sorted(folder.glob('*.bsp')):
        data=path.read_bytes()
        start,size=struct.unpack_from('<II',data,20)
        t=data[start:start+size]
        if len(t)<4: continue
        for i in range(min(int.from_bytes(t[:4],'little'),(len(t)-4)//4)):
            p=struct.unpack_from('<i',t,4+i*4)[0]
            if p<0 or p+40>len(t):continue
            raw,w,h,base,_,_,last=struct.unpack_from('<16s6I',t,p)
            name=raw.split(b'\0')[0].lower()
            end=p+last+w*h//64+2
            if name in seen or not base or end+768>len(t) or not w*h or p+base+w*h>len(t):continue
            seen.add(name)
            ids=np.frombuffer(t,np.uint8,w*h,p+base)[::max(1,w*h//1024)]
            rgb=np.frombuffer(t,np.uint8,768,end).reshape(256,3)[ids]
            v=rgb.max(1)
            x=np.bincount(v//32,minlength=8)/len(v)
            c=v-rgb.min(1)
            x=np.r_[x,(c>48).mean(),(c>100).mean(),(v>240).mean(),(v<16).mean(),v.std()/128,c.std()/128,(rgb.argmax(1)==2).mean(),(v.astype(float).mean()/255)]
            # Положение светлой области и её граница с корпусом.
            pos=np.arange(0,w*h,max(1,w*h//1024))
            u,vv=pos%w,pos//w
            inner=(u>=w//4)&(u<3*w//4)&(vv>=h//4)&(vv<3*h//4)
            lum=v.astype(float)/255
            bright=v>=190
            x=np.r_[x,lum[inner].mean(),lum[~inner].mean(),bright[inner].mean(),bright[~inner].mean(),
                    (v>=220).mean(),(c>70).mean(),(lum**4).mean(),((v>160)&(c>60)).mean()]
            yield name,x,int(b'~' in name)

def train(folder: Path):
    """Обучает MLP 24–12–1 и экспортирует коэффициенты в заголовок клиента."""
    rows=list(samples(folder))
    x=np.stack([r[1] for r in rows])
    y=np.array([r[2] for r in rows])[:,None]
    rng=np.random.default_rng(42)
    val=rng.permutation(len(x))%5==0
    a=rng.normal(size=(25,12))*.6
    b=rng.normal(size=(13,1))*.4
    mean=x[~val].mean(0)
    scale=x[~val].std(0).clip(.03)
    x=(x-mean)/scale
    X=np.c_[x,np.ones(len(x))]
    weight=np.where(y,1/y[~val].mean(),1/(1-y[~val].mean()))*(~val[:,None])/len(x)
    for _ in range(850):
        h=np.tanh(X@a)
        H=np.c_[h,np.ones(len(h))]
        prob=1/(1+np.exp(-H@b))
        err=(prob-y)*weight
        da=X.T@((err@b[:-1].T)*(1-h*h))
        b-=.14*(H.T@err+.001*b)
        a-=.14*(da+.001*a)
    a[:-1]/=scale[:,None]
    a[-1]-=mean@a[:-1]
    print(len(x),y.sum(),val.sum(),'held out ~ positives',y[val].sum(),'detected',y[val][prob[val]>.8].sum(),'false positives',(1-y[val][prob[val]>.8]).sum())
    with Path('compat/goldsrc/emission_weights.hpp').open('w',encoding='utf8') as f:
        print('/** Веса распознавания свечения по гистограмме. Генератор — train_emission.py. */\n#pragma once\nnamespace rse::studio::bsp {',file=f)
        for key,m in [('hiddenEmission',a.T),('outputEmission',b.T)]:
            print(f'inline constexpr float {key}[]={{',file=f)
            for row in m:print(','.join(f'{v:.8f}f' for v in row)+',',file=f)
            print('};',file=f)
        print('}',file=f)
if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('maps', type=Path, help='Half-Life valve/maps directory')
    args = parser.parse_args()
    if not any(args.maps.glob('*.bsp')):
        parser.error('No BSP maps found')
    train(args.maps)
