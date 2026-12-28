# One-bit masks of real names as runs: white shadow, then black ink. Emits a C++ table.
import struct,re
from PIL import Image,ImageDraw,ImageFont
B=ImageFont.truetype('/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf',11);R=ImageFont.truetype('/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf',11)
C="Greenland Iceland Sweden|United Kingdom|Russia|Kazakhstan|France|Ukraine|Uzbekistan|Turkey|Greece|Iraq|Iran|India|Nepal|Tunisia|Algeria|Libya|Saudi Arabia|Yemen|Sudan|Chad|Mali|Senegal|Guinea|Ghana|Nigeria|Ethiopia|Democratic Republic of the Congo|Zambia|Zimbabwe|South Africa".split('|')
T=["Berlin","Cairo","Nairobi","New York City","Bogota","Rio de Janeiro"]
out=[];bits=0
for names,F in((C,B),(T,R)):
    for n in names:
        w=int(F.getlength(n))+3;im=Image.new('1',(w,15));ImageDraw.Draw(im).text((1,1),n,fill=1,font=F);px=im.load();runs=[]
        for y in range(15):
            x=0
            while x<w:
                if px[x,y]:
                    a=x
                    while x<w and px[x,y]:x+=1
                    runs.append((y,a,x-a))
                else:x+=1
        out.append(runs);bits+=(w+7)//8*15
print(f'// names {len(out)} runs {sum(map(len,out))} ink {sum(r[2] for o in out for r in o)} one-bit bytes {bits}')
print('struct R{unsigned char y,x,n;};');
print('static const R runs[]={'+','.join('{%d,%d,%d}'%r for o in out for r in o)+'};')
s=[0]
for o in out:s.append(s[-1]+len(o))
print('static const int at[]={'+','.join(map(str,s))+'};static const int names=%d;'%len(out))
