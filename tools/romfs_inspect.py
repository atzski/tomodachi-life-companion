# SPDX-License-Identifier: GPL-3.0-or-later
"""Lecture seule des mises en page, animations, masques et textes d'une RomFS exportée par l'utilisateur.

  python tools/romfs_inspect.py <romfs> panes|anim|mats|tex <MiseEnPage> [dossier_png]
  python tools/romfs_inspect.py <romfs> text <motif> [langue, ex. EUfr]

Python 3.14 (zstd intégré). Les PNG vont hors du dépôt : ce sont des ressources du jeu.
"""
import os
import struct
import sys
import zlib
from compression import zstd

R = sys.argv[1].rstrip("/\\") + "/" if len(sys.argv) > 3 else sys.exit(__doc__)
REPO = os.path.realpath(os.path.join(os.path.dirname(__file__), ".."))


def z(p):
    b=open(p if os.path.isabs(p) else R+p,'rb').read()
    return zstd.decompress(b) if p.endswith('.zs') else b
def sarc(b):
    assert b[:4]==b'SARC',b[:16]
    e='<' if b[6:8]==b'\xff\xfe' else '>'
    hs=struct.unpack_from(e+'H',b,4)[0];do=struct.unpack_from(e+'I',b,12)[0]
    n=struct.unpack_from(e+'H',b,hs+6)[0];o=hs+12;st=o+16*n+8;r={}
    for i in range(n):
        h,a,s,t=struct.unpack_from(e+'4I',b,o+16*i);q=st+(a&0xffffff)*4
        nm=b[q:b.index(b'\0',q)].decode() if a>>24 else '%08x'%h
        r[nm]=b[do+s:do+t]
    return r


def bntx(b):
    n=struct.unpack_from('<I',b,0x24)[0];pt=struct.unpack_from('<Q',b,0x28)[0];o=[]
    for i in range(n):
        a=struct.unpack_from('<Q',b,pt+8*i)[0];i0=a
        fmt=struct.unpack_from('<I',b,a+0x1c)[0];w,h=struct.unpack_from('<II',b,a+0x24);blk=struct.unpack_from('<I',b,a+0x34)[0]
        nm=struct.unpack_from('<Q',b,a+0x60)[0];l=struct.unpack_from('<H',b,nm)[0]
        sz=struct.unpack_from('<I',b,a+0x50)[0];cs=b[a+0x58:a+0x5c].hex();mp=struct.unpack_from('<Q',b,a+0x70)[0];d=struct.unpack_from('<Q',b,mp)[0]
        o.append(dict(name=b[nm+2:nm+2+l].decode(),fmt=hex(fmt),w=w,h=h,blk=blk,size=sz,comp=cs,off=d,tile=b[a+0x10:a+0x12].hex(),mips=struct.unpack_from('<H',b,a+0x16)[0]))
    return o


def mats(b):
    tx=[];o=[]
    for t,s in secs(b):
        if t=='txl1':
            n=struct.unpack_from('<H',s,8)[0];tx=[cs(s[12+x:]) for x in struct.unpack_from('<%dI'%n,s,12)]
        if t=='mat1':
            n=struct.unpack_from('<H',s,8)[0]
            for a in struct.unpack_from('<%dI'%n,s,12):
                f=struct.unpack_from('<I',s,a+28)[0];p=a+0x2c;d=dict(n=cs(s[a:a+28]),f=hex(f),black=tuple(s[a+36:a+40]),white=tuple(s[a+40:a+44]));T=[]
                for i in range(f&3):T.append((tx[struct.unpack_from('<H',s,p)[0]],s[p+2]&3,s[p+3]&3));p+=4
                d['tex']=T;d['srt']=[]
                for i in range(f>>2&3):d['srt'].append([round(x,3) for x in struct.unpack_from('<5f',s,p)]);p+=20
                p+=(f>>4&3)*16;d['tev']=[s[p+4*i:p+4*i+4].hex() for i in range(f>>6&7)];p+=4*(f>>6&7)
                if f>>9&1:p+=8
                if f>>10&1:d['blend']=s[p:p+4].hex();p+=4
                if f>>12&1:p+=4
                if f>>14&1:d['ind']=[round(x,4) for x in struct.unpack_from('<3f',s,p)]
                o.append(d)
    return o


def L(a):return sarc(z(f'Layout/{a}.Nin_NX_NVN.blarc.zs'))
def secs(b):
    o=struct.unpack_from('<H',b,6)[0];n=struct.unpack_from('<H',b,16)[0]
    for _ in range(n):
        t=b[o:o+4].decode();s=struct.unpack_from('<I',b,o+4)[0];yield t,b[o:o+s];o+=s
def cs(b):return b.split(b'\0')[0].decode('ascii','replace')
def panes(b):
    d=0;r=[]
    for t,s in secs(b):
        if t=='lyt1':r.append((0,'lyt1','',[round(v,1) for v in struct.unpack_from('<4f',s,12)]))
        if t=='pas1':d+=1
        elif t=='pae1':d-=1
        elif t in('pan1','pic1','txt1','wnd1','prt1','bnd1','scr1','ali1'):
            v=struct.unpack_from('<10f',s,44);ex=''
            if t=='prt1':
                q=len(s.rstrip(b'\0'));ex=s[84:].rstrip(b'\0').split(b'\0')[-1][-40:].decode('ascii','replace')
            if t=='pic1':
                ex='col '+' '.join(s[84+4*i:88+4*i].hex() for i in range(4))+' mat%d'%struct.unpack_from('<H',s,100)[0]
            if t=='wnd1':ex='wnd '+s[84:104].hex()
            r.append((d,t,cs(s[12:36]),'a%d'%s[10]+('' if s[8]&1 else ' HIDDEN'),'T%g,%g'%tuple(round(x,1) for x in v[:2]),'R%g'%round(v[5],1),'S%g,%g'%tuple(round(x,3) for x in v[6:8]),'%gx%g'%tuple(round(x,1) for x in v[8:10]),ex))
        elif t=='txl1' or t=='fnl1':
            n=struct.unpack_from('<H',s,8)[0];of=struct.unpack_from('<%dI'%n,s,12);r.append((0,t,[cs(s[12+o:]) for o in of]))
    return r
TN={'FLPA':['tx','ty','tz','rx','ry','rz','sx','sy','w','h'],'FLVI':['vis'],'FLTS':['u','v','rot','su','sv'],'FLTP':['tex'],'FLVC':['c%d'%i for i in range(16)]+['alpha']}
def anim(b):
    R_=[]
    for t,s in secs(b):
        if t=='pat1':
            o=struct.unpack_from('<I',s,12)[0];R_.append(('pat1',cs(s[o:]),'raw',struct.unpack_from('<HH',s,8),struct.unpack_from('<hh',s,20)))
        if t!='pai1':continue
        fr,lp,_,nt,ne,eo=struct.unpack_from('<HBBHHI',s,8);R_.append(('frames',fr,'loop',lp))
        for i in range(ne):
            e=struct.unpack_from('<I',s,eo+4*i)[0];nm=cs(s[e:e+28]);k=s[e+28];tg=s[e+29]
            for j in range(k):
                to=e+struct.unpack_from('<I',s,e+32+4*j)[0];tag=s[to:to+4].decode('ascii','replace')
                for q in range(s[to+4]):
                    c=to+struct.unpack_from('<I',s,to+8+4*q)[0];ix,ta,ct=s[c],s[c+1],s[c+2];nk=struct.unpack_from('<H',s,c+4)[0];ko=c+struct.unpack_from('<I',s,c+8)[0]
                    if ct==2:ks=[tuple(round(x,4) for x in struct.unpack_from('<3f',s,ko+12*m)) for m in range(nk)]
                    elif ct==1:ks=[struct.unpack_from('<fH',s,ko+8*m) for m in range(nk)]
                    else:ks='type%d'%ct
                    a=TN.get(tag,[]);R_.append((nm,'mat' if tg else 'pane',tag,ix,a[ta] if ta<len(a) else ta,ks))
    return R_
def png(p,w,h,px,ch):
    raw=b''.join(b'\0'+px[y*w*ch:(y+1)*w*ch] for y in range(h))
    c=lambda t,d:struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
    open(p,'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,h,8,{1:0,3:2,4:6}[ch],0,0,0))+c(b'IDAT',zlib.compress(raw,6))+c(b'IEND',b''))
def desw(b,off,bw,bh,bpp,blk):
    H=1<<blk;gw=(bw*bpp+63)//64;out=bytearray(bw*bh*bpp)
    for y in range(bh):
        gb=(y//(8*H))*gw*H*512+((y%(8*H))//8)*512;yy=y%8
        for x in range(bw):
            xb=x*bpp;a=off+gb+(xb//64)*H*512+((xb%64)//32)*256+((yy//2)*64 if 0 else ((yy%8)//2)*64)+((xb%32)//16)*32+(yy%2)*16+xb%16
            d=(y*bw+x)*bpp;out[d:d+bpp]=b[a:a+bpp]
    return out
def bc4(b,t,off=None,bpp=8,sub=0):
    w,h=t['w'],t['h'];bw,bh=(w+3)//4,(h+3)//4
    o=desw(b,t['off'],bw,bh,bpp,t['blk']);px=bytearray(w*h)
    for by in range(bh):
        for bx in range(bw):
            q=(by*bw+bx)*bpp+sub;a,c=o[q],o[q+1];v=int.from_bytes(o[q+2:q+8],'little')
            p=[a,c]+([((7-i)*a+i*c)//7 for i in range(1,7)] if a>c else [((5-i)*a+i*c)//5 for i in range(1,5)]+[0,255])
            for i in range(16):
                x,y=bx*4+i%4,by*4+i//4
                if x<w and y<h:px[y*w+x]=p[(v>>(3*i))&7]
    return px


def msbt(b):
    o=32;l={};t=[]
    for _ in range(struct.unpack_from('<H',b,14)[0]):
        g,n=b[o:o+4],struct.unpack_from('<I',b,o+4)[0];d=b[o+16:o+16+n]
        if g==b'LBL1':
            for i in range(struct.unpack_from('<I',d)[0]):
                c,q=struct.unpack_from('<II',d,4+8*i)
                for _ in range(c):
                    m=d[q];l[struct.unpack_from('<I',d,q+1+m)[0]]=d[q+1:q+1+m].decode();q+=5+m
        if g==b'TXT2':
            c=struct.unpack_from('<I',d)[0];of=list(struct.unpack_from('<%dI'%c,d,4))+[n]
            t=[d[of[i]:of[i+1]].decode('utf-16le','replace').strip('\0') for i in range(c)]
        o+=16+(n+15&~15)
    return {l.get(i,i):x for i,x in enumerate(t)}


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    cmd, name = sys.argv[2], sys.argv[3]
    extra = sys.argv[4] if len(sys.argv) > 4 else None
    if cmd == "text":
        for k, v in sarc(z(f"Mals/{extra or 'EUfr'}.Product.100.sarc.zs")).items():
            for label, text in msbt(v).items() if v[:8] == b"MsgStdBn" else ():
                if name.lower() in text.lower() or name.lower() in str(label).lower():
                    print(k, label, repr(text))
        return
    for k, v in L(name).items():
        if cmd == "panes" and k.endswith("bflyt"):
            for row in panes(v):
                print("  " * row[0], *row[1:])
        elif cmd == "mats" and k.endswith("bflyt"):
            print(*mats(v), sep="\n")
        elif cmd == "anim" and k.endswith("bflan"):
            print("--", k)
            print(*anim(v), sep="\n")
        elif cmd == "tex" and k.endswith("bntx"):
            for x in bntx(v):
                print(x)
                if extra and x["fmt"] == "0x1d01":
                    out = os.path.realpath(extra)
                    if out.lower().startswith(REPO.lower()):
                        sys.exit("Refus : les images du jeu ne vont pas dans le dépôt.")
                    png(os.path.join(out, x["name"].replace("^", "_").replace("+", "_") + ".png"),
                        x["w"], x["h"], bytes(bc4(v, x)), 1)


main()
