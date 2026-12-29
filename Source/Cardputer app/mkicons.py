# Makes the icons and the big digits for a 240x135 screen: 4 bits for each dot.
import subprocess,io
from PIL import Image,ImageDraw,ImageFont
S=1.875; Z=8
#      name       width and height in Flipper dots
want=[('engine',13,9),('oil',13,8),('battery',10,8),('fuel',8,9),('tire',10,9),('brake',9,9),('beam',11,8),('warn',9,8),('folder',10,8),
('slight',11,11),('turn',11,11),('sharp',11,11),('around',11,11),('keep',11,11),('stop',11,11),('goal',11,11),('car',10,11),
('key_ok',0,0),('key_back',0,0),('car_body',0,0),('car_glass',0,0),('car_lines',0,0),('warn_full',0,0),('warn_in',0,0),('p_gauge',9,9),('p_temp',9,9),('p_chip',9,9),('p_graph',9,9),('p_game',9,9),('p_code',9,9),('p_pc',9,9),('p_cog',9,9),('p_power',9,9),('p_force',9,9),('p_timer',9,9),('p_car',10,8),('p_down',9,9),('p_keys',9,9),('p_sound',9,9),('p_colors',9,9),('p_battery',9,9),('p_bt',9,9),('p_screen',9,9),('p_disc',9,9),('p_engine',9,9)]
data=[]
def pack(im):
    at=len(data); px=list(im.getdata())
    for y in range(im.height):
        r=[min(15,round((v/255)**0.9*15)) for v in px[y*im.width:(y+1)*im.width]]+[0]
        data.extend(r[i]|r[i+1]<<4 for i in range(0,im.width,2))
    return at
rows=[]
for n,w,h in want:
    p=f'icons/{n}.svg'; exact=not w
    if exact:
        vb=open(p).read().split('viewBox="')[1].split('"')[0].split(); W,H=int(vb[2]),int(vb[3])
        png=subprocess.run(['rsvg-convert','-w',str(W*Z),'-h',str(H*Z),p],capture_output=True).stdout; a=Image.open(io.BytesIO(png)).convert('RGBA').getchannel('A')
    else:
        W,H=round(w*S),round(h*S); png=subprocess.run(['rsvg-convert','-w','1536','-h','1536',p],capture_output=True).stdout
        a=Image.open(io.BytesIO(png)).convert('RGBA').getchannel('A'); a=a.crop(a.getbbox()); k=min(W*Z/a.width,H*Z/a.height); a=a.resize((round(a.width*k),round(a.height*k)),Image.LANCZOS)
        b=Image.new('L',(W*Z,H*Z),0); b.paste(a,((W*Z-a.width)//2//Z*Z,(H*Z-a.height)//2)); a=b
    a=a.resize((W,H),Image.BOX); rows.append((n,pack(a),W,H))
out=['// Made by mkicons.py from Material Design Icons (Pictogrammers, Apache 2.0), our own drawings and Roboto (OFL).','#pragma once','#include <stdint.h>','typedef struct { uint16_t at; uint8_t w, h; } Picture;']
out.append('static const Picture icons[] = {'+','.join('{%d,%d,%d}'%r[1:] for r in rows)+'};')
# digits: every size that the screens use, in Flipper dots
R='/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf'
import os,glob
if not os.path.exists(R): R=glob.glob('/usr/share/fonts/**/Roboto*wght*.ttf',recursive=True)[0]
sizes=[(19,34),(13,24),(18,26),(13,16),(7,11)]; chars='0123456789RN-'
out.append('static const uint8_t digit_sizes[%d][2] = {'%len(sizes)+','.join('{%d,%d}'%s for s in sizes)+'};')
f0=ImageFont.truetype(R,100); names=[a['name'] for a in f0.get_variation_axes()]
def font(px,wd,wt):
    f=ImageFont.truetype(R,px); f.set_variation_by_axes([wt if b'eight' in (n if isinstance(n,bytes) else n.encode()) else wd for n in names]); return f
allrows=[]
for w,h in sizes:
    W,H=round(w*S),round(h*S); ratio=W/H; wt=760 if h>12 else 720; wd=next((q for q in range(100,74,-3) if (lambda f:max(f.getbbox(c)[2]-f.getbbox(c)[0] for c in '023456789')*H/(f.getbbox('H',anchor='ls')[3]-f.getbbox('H',anchor='ls')[1])<=W)(font(400,q,wt))),75)
    f=font(1000,wd,wt); bb=f.getbbox('H',anchor='ls'); f=font(round(1000*H*Z/(bb[3]-bb[1])),wd,wt); r=[]
    widest=max(f.getbbox(c,anchor='ls')[2]-f.getbbox(c,anchor='ls')[0] for c in '0234567890')
    k=min(1,W*Z/widest)
    for c in chars:
        x0,y0,x1,y1=f.getbbox(c,anchor='ls'); g=Image.new('L',(x1-x0+4,H*Z),0); ImageDraw.Draw(g).text((-x0+2,H*Z),c,font=f,fill=255,anchor='ls')
        kk=min(k if c in '0123456789' else 1,W*Z/g.width); g=g.resize((max(1,round(g.width*kk)),H*Z),Image.LANCZOS)
        cell=Image.new('L',(W*Z,H*Z),0); cell.paste(g,((W*Z-g.width)//2//Z*Z if c=='1' else (W*Z-g.width)//2,0)); r.append((pack(cell.resize((W,H),Image.BOX)),W,H))
    allrows.append(r)
out.append('static const Picture digits[%d][13] = {'%len(sizes)+','.join('{'+','.join('{%d,%d,%d}'%q for q in r)+'}' for r in allrows)+'};')
assert len(data)<65536,len(data)
out.append('static const uint8_t picture_dots[] = {'+','.join(map(str,data))+'};')
open('main/icons.h','w').write('\n'.join(out)+'\n'); print(len(data),'bytes',names)
