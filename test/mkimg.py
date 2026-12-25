# Test images: 160x144 with a frame and a Bayer-dithered 128x112 "photo" in the middle
from PIL import Image
import math
B=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5]
for k in (0,1):
    im=Image.new('L',(160,144)); q=[[0]*160 for _ in range(144)]
    for y in range(144):
        for x in range(160):
            if 16<=x<144 and 16<=y<128:
                u,v=x-80,y-72; r=math.hypot(u,v)
                g=(1-r/90 if k==0 else .5+.5*math.sin(u/9)*math.cos(v/11))
                if k==0 and r<34: g=.5+.5*(-u-v)/48
                q[y][x]=3-max(0,min(3,int(g*3+B[(y%4)*4+x%4]/16)))
            else: q[y][x]=3 if (x//4+y//4)%2 else 1+k
    d=bytearray()
    for ty in range(18):
        for tx in range(20):
            for y in range(8):
                r=q[ty*8+y][tx*8:tx*8+8]
                d.append(sum((p&1)<<(7-i) for i,p in enumerate(r))); d.append(sum((p>>1)<<(7-i) for i,p in enumerate(r)))
    open(f'build/in{k}.2bpp','wb').write(d)
