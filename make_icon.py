"""Generate multi-resolution Windows icon and Win32 resource file."""
from PIL import Image, ImageDraw
import struct as s
from pathlib import Path
root=Path(__file__).resolve().parent
sizes=(16,20,24,32,40,48,64,128,256)
images=[]
for n in sizes:
    k=8; im=Image.new('RGBA',(n*k,n*k));d=ImageDraw.Draw(im)
    def p(v):return round(v*n*k/64)
    def rect(b,fill,outline=None,w=1,r=0):d.rounded_rectangle(tuple(map(p,b)),radius=p(r),fill=fill,outline=outline,width=max(1,p(w)))
    rect((3,8,61,57),'#263645',r=6)
    rect((6,11,58,54),'#FFFFFF',r=3)
    rect((8,13,56,22),'#DCE7EF',r=2)
    d.line((p(7),p(23),p(57),p(23)),fill='#7B8995',width=p(2))
    d.ellipse((p(21),p(27),p(43),p(49)),fill='#BD3740')
    d.line((p(27),p(33),p(37),p(43)),fill='white',width=p(4))
    d.line((p(37),p(33),p(27),p(43)),fill='white',width=p(4))
    im=im.resize((n,n),Image.Resampling.LANCZOS)
    if n==256: im.save(root/'DialogAway-icon.png')
    # DIBs (not PNG) for maximum compatibility with NSIS and Windows icon loaders.
    raw=bytearray(); mask=bytearray(); stride=((n+31)//32)*4
    for y in range(n-1,-1,-1):
        bits=bytearray(stride)
        for x in range(n):
            r,g,b,a=im.getpixel((x,y));raw.extend((b,g,r,a))
            if a==0:bits[x//8]|=0x80>>(x%8)
        mask.extend(bits)
    dib=s.pack('<IiiHHIIiiII',40,n,2*n,1,32,0,len(raw)+len(mask),0,0,0,0)+raw+mask
    images.append((n,dib))
header=s.pack('<HHH',0,1,len(images)); off=6+16*len(images); directory=b''; group=header
for i,(n,buf) in enumerate(images,1):
    common=s.pack('<BBBBHHI',n%256,n%256,0,0,1,32,len(buf));directory+=common+s.pack('<I',off);group+=common+s.pack('<H',i);off+=len(buf)
(root/'DialogAway.ico').write_bytes(header+directory+b''.join(b for _,b in images))
# Standard Microsoft .res stream; integer resource identifiers, DWORD aligned.
def pad(b):return b+b'\0'*((-len(b))%4)
def res(typ,num,buf,lang=0x409):
    h=s.pack('<HHHHIHHII',0xffff,typ,0xffff,num,0,0x1030,lang,0,0)
    return s.pack('<II',len(buf),8+len(h))+h+pad(buf)
(root/'DialogAway.res').write_bytes(s.pack('<IIHHHHIHHII',0,32,0xffff,0,0xffff,0,0,0,0,0,0)+b''.join(res(3,i,b) for i,(_,b) in enumerate(images,1))+res(14,101,group))

# NSIS uses a smaller group of icon sizes with the identical artwork.
subset=[(n,b) for n,b in images if n in (16,32,48,64)]
head=s.pack('<HHH',0,1,len(subset));off=6+16*len(subset);directory=b''
for n,buf in subset:
    directory+=s.pack('<BBBBHHII',n,n,0,0,1,32,len(buf),off);off+=len(buf)
(root/'DialogAway-setup.ico').write_bytes(head+directory+b''.join(b for _,b in subset))
