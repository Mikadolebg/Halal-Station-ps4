"""A place of the time of cartridges: 320 by 180, few colours, no blend but the grain."""
import numpy as np
from PIL import Image
W,H=320,180
B=np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]])/16.+1/32.
def h2(c): return np.array([int(c[i:i+2],16) for i in (1,3,5)],np.uint8)
def noise1(n,step,r): k=r.random(n//step+3); x=np.arange(n)/step; i=x.astype(int); f=x-i; f=f*f*(3-2*f); return k[i]*(1-f)+k[i+1]*f
PAL={'day':dict(sky=['#2f6bd8','#4a8cf0','#6fb0ff','#9fd0ff','#d3ecff'],sun=('#fff6c8','#ffe27a'),cloud=('#ffffff','#cfe4ff','#a7c8f5'),far=('#7ea6e0','#6a93d2'),near=('#4d7bbf','#3c66a8'),hill=('#3fae5a','#2f8f4c','#247540'),earth=('#b5713f','#8d5230','#6b3c26'),grass=('#7be05a','#4dbb48'),stars=0),
 'dusk':dict(sky=['#2a1450','#57206e','#a0327c','#e8566a','#ff9a5c','#ffd27a'],sun=('#fff0b0','#ffb84d'),cloud=('#ff9ea0','#d9608a','#8e3a80'),far=('#7a2f78','#64266c'),near=('#451c58','#37164a'),hill=('#2c5a5a','#214647','#183537'),earth=('#5b3250','#432441','#301a32'),grass=('#58b06c','#37805a'),stars=40),
 'night':dict(sky=['#070b22','#0d1436','#15204e','#1f3068','#2f4a86'],sun=('#f4f1dc','#cfd4e6'),cloud=('#4a5f9a','#34477e','#253463'),far=('#1c2a5c','#17234f'),near=('#111a40','#0d1434'),hill=('#1c4a55','#143943','#0e2a34'),earth=('#33305c','#262449','#1a1937'),grass=('#3fa07c','#2a7564'),stars=120)}
def make(name,seed):
    p=PAL[name]; r=np.random.default_rng(seed); im=np.zeros((H,W,3),np.uint8); yy,xx=np.mgrid[0:H,0:W]
    s=[h2(c) for c in p['sky']]; t=np.clip(yy/132,0,.9999)**1.05*(len(s)-1); i=t.astype(int); up=(t-i)>np.tile(B,(H//4+1,W//4+1))[:H,:W]
    im[:]=np.array(s)[np.minimum(i+up,len(s)-1)]
    for _ in range(p['stars']): x,y=r.integers(0,W),r.integers(0,90); im[y,x]=h2('#ffffff') if r.random()>.5 else h2('#9fb0e8')
    cx,cy,R=236,58,(22 if name!='dusk' else 30); cy=cy if name!='dusk' else 96; d=(xx-cx)**2+(yy-cy)**2
    a,b=map(h2,p['sun']); im[d<=R*R]=a; im[(d<=R*R)&((xx-cx+R*.34)**2+(yy-cy+R*.34)**2>(R*1.02)**2)]=b
    if name=='night': 
        for ox,oy,rr in ((-7,-5,4),(5,4,5),(-3,9,3)): im[(xx-cx-ox)**2+(yy-cy-oy)**2<=rr*rr]=b
    if name=='dusk':
        for k,y in enumerate(range(cy-6,cy+R,6)): im[y:y+1+k//2,:][(d[y:y+1+k//2,:]<=R*R)]=s[3]
    c=[h2(q) for q in p['cloud']]
    def cloud(x0,y0,n,sz):
        m=np.zeros((H,W),bool)
        for k in range(n): x=x0+k*sz*.9; q=sz*(.65+.6*np.sin(np.pi*(k+.5)/n)*r.uniform(.8,1.15)); m|=((xx-x)**2+(yy-y0)**2<=q*q)
        m&=yy<=y0+2; im[m]=c[1]; hi=m&~np.roll(np.roll(m,2,0),1,1); im[hi]=c[0]; low=m&(yy>=y0); im[low]=c[2]
    for x0,y0,n,z in ((18,44,6,8),(120,30,5,6),(262,30,5,7),(170,78,4,5),(60,84,5,5)): cloud(x0,y0,n,z)
    def range_(base,amp,step,cols,seedk):
        q=np.random.default_rng(seedk); h=base-amp*(noise1(W,step,q)*.7+noise1(W,step//3,q)*.3); h=np.round(h).astype(int); m=yy>=h[None,:]; im[m]=h2(cols[0]); lit=m&((xx+yy*2)%7<3)&(yy<h[None,:]+22); im[lit]=h2(cols[1])
        return h
    range_(134,52,42,p['far'],seed+1); range_(142,34,27,p['near'],seed+2)
    q=np.random.default_rng(seed+3); h=np.round(142-14*noise1(W,54,q)).astype(int); m=yy>=h[None,:]; g=[h2(z) for z in p['hill']]; im[m]=g[1]; im[m&(yy<h[None,:]+3)]=g[0]
    for _ in range(26): # round trees
        x=int(r.integers(0,W)); y=h[x]+r.integers(-1,8); rr=int(r.integers(3,7)); m=(xx-x)**2+(yy-y)**2<=rr*rr; im[m]=g[2]; im[m&((xx-x)+(yy-y)<-rr*.5)]=g[0]
    e=[h2(z) for z in p['earth']]; gr=[h2(z) for z in p['grass']]; top=152 # the ground, in tiles of eight
    im[top:]=e[1]; 
    for ty in range(top,H,8):
        for tx in range(0,W,8):
            if ((tx+ty)//8*7919)%5<2: im[ty+2:ty+4,tx+2:tx+4]=e[0]; im[ty+5:ty+7,tx+5:tx+7]=e[2]
            im[ty:ty+8,tx]=np.where(((np.arange(8))[: len(im[ty:ty+8])]%8==0)[:,None],e[2],im[ty:ty+8,tx])
    im[top:top+3]=gr[0]; im[top+3:top+5]=gr[1]
    for x in range(0,W): 
        if (x*37)%11<5: im[top+5:top+5+(x*13)%3+1,x]=gr[1]
        if (x*53)%23==0: im[top-2:top,x]=gr[0]
    return im
