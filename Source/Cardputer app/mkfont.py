# Makes smooth letters with their own natural spacing, in a few widths, plus how wide the Flipper's letters are.
# Text uses the widest letters that fit in the room it has on the Flipper, so every screen still lines up.
from PIL import Image,ImageDraw,ImageFont
S=1.875; Z=4; R='/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf'
rows=[tuple(map(int,l.split())) for l in open('font.txt')]
#        size, weight, widths
spec={0:(20.4,700,(100,88,75)),1:(17.6,520,(100,88,75)),2:(36,700,(100,88,75)),3:(13.4,650,(100,88,75)),4:(10.2,720,(100,88,75))}
def font(px,wd,wt):
    f=ImageFont.truetype(R,px); ax=[a['name'] for a in f.get_variation_axes()]; f.set_variation_by_axes([wt if b'eight' in n else wd for n in ax]); return f
out=['// Made by mkfont.py from Roboto (SIL Open Font License). 4 bits for each dot.','#pragma once','#include <stdint.h>',
'typedef struct { uint16_t at; uint8_t w, h; int8_t x, y; uint8_t adv; } Glyph; // adv in eighths of a dot',
'typedef struct { uint8_t adv, one; } Room; // on the Flipper, and when it is the last letter']
data=[]
for k in range(5):
    size,wt,wds=spec[k]; have=[r[1] for r in rows if (r[0]==k if k<3 else r[0]==1)]
    for v,wd in enumerate(wds):
        f=font(size*Z,wd,wt); tab={}
        for c in have:
            ch=chr(c); adv=min(255,round(f.getlength(ch)/Z*8)); x0,y0,x1,y1=f.getbbox(ch,anchor='ls')
            if x1<=x0 or ch==' ': tab[c]=(0,0,0,0,0,adv); continue
            best=None
            for off in (range(-1,2) if ch in '1iIl|!.:' else [0]):
                W=((x1-x0)//Z+3)*Z; H=((y1-y0)//Z+3)*Z; left=(x0+off)//Z; top=y0//Z-1
                im=Image.new('L',(W+Z,H+Z),0); ImageDraw.Draw(im).text((off-left*Z,-top*Z),ch,font=f,fill=255,anchor='ls')
                q=im.resize((im.width//Z,im.height//Z),Image.BOX); s=sum(p*p for p in q.getdata())
                if best is None or s>best[0]*1.02: best=(s,q,left,top)
            _,q,left,top=best; bb=q.point(lambda v:255 if v>=8 else 0).getbbox(); g=q.crop(bb); px=list(g.getdata()); at=len(data)
            for y in range(g.height):
                r=[min(15,round((p/255)**0.85*15)) for p in px[y*g.width:(y+1)*g.width]]+[0]
                data+=[r[i]|r[i+1]<<4 for i in range(0,g.width,2)]
            tab[c]=(at,g.width,g.height,left+bb[0],top+bb[1],adv)
        out.append('static const Glyph font%d_%d[96] = {'%(k,v)+','.join('{%d,%d,%d,%d,%d,%d}'%tab.get(c,(0,0,0,0,0,0)) for c in range(32,128))+'};')
    room={r[1]:(r[2],r[3]) for r in rows if r[0]==(1 if k>=3 else k)}
    out.append('static const Room room%d[96] = {'%k+','.join('{%d,%d}'%room.get(c,(0,0)) for c in range(32,128))+'};')
assert len(data)<65536,len(data)
out.append('static const Glyph* const fonts[5][3] = {{font0_0,font0_1,font0_2},{font1_0,font1_1,font1_2},{font2_0,font2_1,font2_2},{font3_0,font3_1,font3_2},{font4_0,font4_1,font4_2}};')
out.append('static const Room* const rooms[5] = {room0,room1,room2,room3,room4};')
out.append('static const uint8_t font_dots[] = {'+','.join(map(str,data))+'};'); open('main/font.h','w').write('\n'.join(out)+'\n'); print(len(data),'bytes')
