import struct
T=dict(CARD=22,CTTAB=23,FLIP=24,CLIP=25,DATA=26,DRAW=21,TIME=1,HOURS=2,MINUTES=3,SECONDS=4,COLON=5,DAY=6,DATE=7,MONTH=8,AMPM=9,BATTERY=10,BATTPCT=11,LINK=12,UNREAD=13,TEXT=14,BOX=15,LINE=16,RING=17,TICKS=18,DAYBAR=19,YEAR=20)
def rle(pix, w, h):
    # pix: list of colour indices (0-7) or None (clear), row by row
    out=[]; i=0; n=w*h
    while i<n:
        c=pix[i]; j=i
        if c is None:
            while j<n and pix[j] is None and j-i<128: j+=1
            out.append(j-i-1)
        else:
            while j<n and pix[j]==c and j-i<16: j+=1
            out.append(0x80|(c<<4)|(j-i-1))
        i=j
    return bytes(out)
def blk(t,x,y,w=0,h=0,th=0,col=0,c2=7,rot=0,spin=0,slant=0,font=0,flags=0,extra=0,text=b''):
    if t=='TEXT': extra=len(text)
    if t in ('DRAW','FLIP'): extra=len(text)&255; th=len(text)>>8
    return bytes([T[t],x+64,y+64,w,h,th,(col&7)|((c2&7)<<4),rot&255,spin,slant&255,font,flags,extra])+text
def step(i,dx=0,dy=0,turn=0,size=100,col=255,wait=0,takes=10,ease=0,then=0,show=0):
    return bytes([i,dx&255,dy&255,turn&255,size,col,wait,takes,ease|(then<<4),show])
def flip(frames,w,h,dur=4):
    out=bytes([len(frames),dur])
    for f in frames:
        r=rle(f,w,h); out+=bytes([len(r)&255,len(r)>>8])+r
    return out
def face(name,blocks,bg=7,anim=None):
    n=name.encode()
    a=b''
    if anim: a=b'A'+bytes([anim[0],len(anim[1])])+b''.join(anim[1])
    return b'PF'+bytes([1,bg,len(n)])+n+bytes([len(blocks)])+b''.join(blocks)+a
F91=face('My F-91W',[
  blk('DAY',45,8,10,14,2,slant=2,extra=3),
  blk('DATE',97,8,11,14,2,slant=2,extra=3),
  blk('AMPM',7,18,th=1,extra=1),
  blk('HOURS',8,30,16,34,4,slant=3,extra=2),
  blk('COLON',46,30,0,34,3,slant=3),
  blk('MINUTES',54,30,16,34,4,slant=3,extra=4),
  blk('SECONDS',96,39,12,25,3,slant=3,extra=2),
])
ANALOG=face('Spin',[
  blk('TICKS',30,0,70,4,2),
  blk('RING',30,0,71,0,1),
  blk('LINE',65,35,22,0,3,spin=3),
  blk('LINE',65,35,30,0,2,spin=2),
  blk('LINE',65,35,32,0,1,col=4,spin=1),
  blk('DAY',2,2,th=1,font=2),
  blk('DATE',108,2,th=1,font=2,extra=1),
  blk('TEXT',2,62,th=1,text=b'SPIN'),
  blk('BATTERY',108,60),
])
FUN=face('Tilt',[
  blk('TIME',10,14,14,30,3,rot=-8&255,flags=16,c2=1),
  blk('BOX',0,52,131,19,0,col=1),
  blk('DAY',6,57,th=1,font=2,col=7),
  blk('MONTH',30,57,th=1,font=2,col=7),
  blk('DATE',52,57,th=1,font=2,col=7),
  blk('SECONDS',100,54,6,10,2,font=1,col=6),
  blk('TEXT',90,4,th=1,text=b'HELLO',flags=32,col=7,c2=4, rot=20),
],bg=7)
import math
_pix=[]
for y in range(40):
    for x in range(60):
        d=math.hypot(x-30,y-20)
        _pix.append(4 if d<8 else 6 if 12<d<15 else (1 if (x+y)%7==0 and d<19 else None))
DRAWN=face('Sun',[blk('DRAW',36,16,60,40,text=rle(_pix,60,40)), blk('TIME',4,2,6,10,1,font=1)])
CARDS=face('Cards',[blk('CARD',0,0,0,100,extra=0),blk('CARD',0,0,1,100,extra=0),blk('CARD',0,0,2,100,extra=0),blk('CARD',0,0,3,100,extra=0),blk('CTTAB',102,0)],bg=0,
    anim=(1,[step(0,dx=-100,dy=-60,turn=-40,takes=8,ease=1),step(1,dx=-100,dy=-60,turn=-50,wait=3,takes=8,ease=1),step(2,dx=-100,dy=-60,turn=-60,wait=6,takes=8,ease=1),step(3,dx=-100,dy=-60,turn=-70,wait=9,takes=8,ease=1),step(4,dy=-20,wait=17,takes=6,ease=1)]))
_f=[[ (4 if (x-8)**2+(y-6)**2< (9 if k else 25) else None) for y in range(12) for x in range(16)] for k in range(2)]
_f=[[(4 if (x-8)**2+(y-6)**2<(9 if k else 25) else None) for y in range(12) for x in range(16)] for k in range(2)]
_f=[[ (4 if (xy%16-8)**2+(xy//16-6)**2<(9 if k else 25) else None) for xy in range(192)] for k in range(2)]
MIX=face('Mix',[blk('CLIP',10,10,60,40,extra=1),blk('TIME',0,14,14,30,3),blk('FLIP',90,8,16,12,text=flip(_f,16,12,4)),blk('DATA',4,56,th=1,extra=0),blk('DATA',70,56,th=1,extra=1)],anim=(2,[step(1,dy=-40,takes=10,ease=1)]))
if __name__=='__main__':
    for n,f in [('f91',F91),('analog',ANALOG),('fun',FUN)]: print(n,len(f))
