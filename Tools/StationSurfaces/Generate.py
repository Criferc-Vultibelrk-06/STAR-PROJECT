"""Generate the seamless 2-metre RGBA surface tiles (colour gain, normal XY, roughness)."""
from pathlib import Path
import numpy as np
from PIL import Image

root = Path(__file__).parent
size = 512
rng = np.random.default_rng(11827)
y, x = np.mgrid[:size, :size]
def noise(cells):
    seeds = rng.normal(0, 1, (cells,cells))
    px=x*cells/size
    py=y*cells/size
    a,b=px.astype(int),py.astype(int)
    u,v=px-a,py-b
    u=u*u*(3-2*u)
    v=v*v*(3-2*v)
    return (seeds[b,a]*(1-u)+seeds[b,(a+1)%cells]*u)*(1-v)+(seeds[(b+1)%cells,a]*(1-u)+seeds[(b+1)%cells,(a+1)%cells]*u)*v
def save(name, value, height, rough):
    nx=(np.roll(height,1,1)-np.roll(height,-1,1))*.5
    ny=(np.roll(height,1,0)-np.roll(height,-1,0))*.5
    norm=np.sqrt(1+nx*nx+ny*ny)
    data=np.stack((value,.5+.5*nx/norm,.5+.5*ny/norm,rough),-1)
    Image.fromarray(np.uint8(np.clip(data,0,1)*255+.5)).save(root/(name+'.png'))
fine=noise(190)
medium=noise(67)
cloud=noise(5)
joint=np.exp(-np.minimum.reduce([x%256,256-x%256,y%128,128-y%128])**2/1.8)
chips=np.maximum(medium-.54,0)
save('Terrazzo',.65+.072*cloud+.095*fine+.14*chips-.32*joint,.22*fine+.32*chips-1.3*joint,.64+.055*medium+.11*joint)
brush=(rng.normal(size=(size,1))*.4+np.sin(y*2*np.pi/7.11111111)*.3)*(.62+.1*noise(12))
save('Steel',.67+.13*brush+.025*cloud,.29*brush+.035*fine,.36+.12*brush+.035*medium)
edge=np.exp(-np.minimum(x,size-x)**2/2.8)
save('Enamel',.72+.023*cloud+.018*fine-.23*edge,.085*fine-.72*edge,.41+.022*fine+.07*edge)
