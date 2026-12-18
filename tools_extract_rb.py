import zlib,struct,os,sys
from PIL import Image
d=open('sw/Lemonade Tycoon/Lemonade.RB','rb').read()
# records: locate all 18-byte headers ending with magic 27 12 74 19 followed by zlib 78 xx
mag=bytes.fromhex('27127419')
recs=[]; pos=0
while True:
    j=d.find(mag,pos)
    if j<0: break
    pos=j+1
    if j+4>=len(d) or d[j+4]!=0x78: continue
    if j-14<0: continue
    w,h,bpp,cl,ul=struct.unpack('<HHHII', d[j-14:j])
    try:
        out=zlib.decompress(d[j+4:j+4+cl])
    except Exception:
        continue
    recs.append(dict(hdr=j-14,comp=j+4,w=w,h=h,bpp=bpp,cl=cl,ul=ul,out=out))
print('records',len(recs))
os.makedirs('extract/png',exist_ok=True)
meta=[]
for i,r in enumerate(recs):
    out=r['out']; w,h,bpp=r['w'],r['h'],r['bpp']
    im=None
    if w>0 and h>0:
        if bpp==2 and len(out)>=w*h*2:
            # big-endian RGB565
            px=bytearray(w*h*3)
            for k in range(w*h):
                v=out[2*k]|(out[2*k+1]<<8)
                rr=(v>>11)&0x1f; gg=(v>>5)&0x3f; bb=v&0x1f
                px[3*k]=rr*255//31; px[3*k+1]=gg*255//63; px[3*k+2]=bb*255//31
            im=Image.frombytes('RGB',(w,h),bytes(px))
        elif bpp==3 and len(out)>=w*h*3:
            im=Image.frombytes('RGB',(w,h),out[:w*h*3])
        elif bpp==4 and len(out)>=w*h:
            im=Image.frombytes('L',(w,h),out[:w*h])
        else:
            print('unhandled',i,r['hdr'],w,h,bpp,len(out))
    if im:
        fn=f'extract/png/{i:03d}_{r["hdr"]:06x}_{w}x{h}_b{bpp}.png'
        im.save(fn)
    meta.append(r)
import json
json.dump([{k:v for k,v in r.items() if k!='out'} for r in meta], open('extract/recs.json','w'))
print('saved pngs', len(os.listdir('extract/png')))
