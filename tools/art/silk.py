"""Folds of light: sheets that bend over each other, each lit from its own side."""
import numpy as np
from PIL import Image
def srgb(s): s=np.clip(s,0,1); return np.where(s<=.0031308,s*12.92,1.055*np.maximum(s,1e-9)**(1/2.4)-.055)
def lin(h): c=np.array([int(h[i:i+2],16) for i in (1,3,5)])/255.; return np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
def silk(W,H,seed,cols,back):
    r=np.random.default_rng(seed); y,x=np.mgrid[0:H,0:W].astype(np.float64); x=x/H; y=y/H
    out=np.ones((H,W,3))*lin(back[0]); g=np.clip((x/1.78*.6+y*.5),0,1)[...,None]; out=out*(1-g)+lin(back[1])*g
    n=len(cols)
    for i,(c0,c1,c2) in enumerate(cols):
        # the edge of the sheet: a slow curve across the screen
        k=i/(n-1) if n>1 else 0; a=-.42+.10*r.random(); u=x*np.cos(a)+y*np.sin(a); v=-x*np.sin(a)+y*np.cos(a)
        ph=r.random(6)*6.28; base=.52+.62*k
        e=base+.17*np.sin(u*2.0+ph[0])+.07*np.sin(u*3.7+ph[1])+.02*np.sin(u*7.1+ph[2]); d=v-e+0.0 # below it is the sheet
        s=1/(1+np.exp(np.clip(-d*H*1.6,-60,60)))
        # its folds, soft, and the light on them
        f=np.sin(d*(7.5+3*r.random())+1.2*np.sin(u*2.6+ph[3])+ph[4])*.5+.5; f2=np.sin(d*17+2.2*np.sin(u*1.9+ph[5]))*.5+.5
        t=np.clip(d/.62,0,1)[...,None]; body=lin(c0)*(1-t)+lin(c1)*t; sh=(.62+.55*f**1.6+.10*f2)[...,None]
        rim=np.exp(-np.clip(d,0,9)*26)[...,None]*.85+np.exp(-np.clip(d,0,9)*7)[...,None]*.28; lit=body*sh+lin(c2)*rim
        # the shade it throws on what is behind
        sd=np.exp(-np.clip(-d,0,9)*13)[...,None]*.55*(1-s[...,None]); out=out*(1-sd)
        out=out*(1-s[...,None])+lit*s[...,None]
    return out
SETS={'a':(['#0b1030','#2a1458'],[('#3b2bd8','#1a1470','#9fb4ff'),('#7a34e8','#2b1a96','#e3b6ff'),('#e0448f','#6b1fa8','#ffd0dc'),('#ff8a4c','#c42f7a','#ffe7c9')]),
 'b':(['#04202b','#0a2c4a'],[('#0f6fae','#083a66','#a9e6ff'),('#10a5a8','#0a4c74','#c4fff4'),('#35c98b','#0b6a7a','#e4ffd9'),('#b9e35a','#1a9a7c','#ffffe0')]),
 'c':(['#1b0f2e','#3a1230'],[('#5b2a9d','#2b1450','#d3b4ff'),('#c43a6e','#5a1a58','#ffc2d4'),('#f26a4b','#97264f','#ffdcc0'),('#ffc15a','#e0563f','#fff6d6')])}
