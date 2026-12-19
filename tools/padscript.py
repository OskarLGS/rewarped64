# usage: script.py out.rec total "frame:button[:hold]" ...   buttons: start x down up left right o tri sq
import sys
bits=dict(select=0,start=3,up=4,right=5,down=6,left=7,l2=8,r2=9,l1=10,r1=11,tri=12,o=13,x=14,sq=15)
total=int(sys.argv[2]); fr=[0xFFFF]*total
for a in sys.argv[3:]:
    p=a.split(':'); f=int(p[0]); h=int(p[2]) if len(p)>2 else 4
    for i in range(f,min(total,f+h)): fr[i]&=~(1<<bits[p[1]])
open(sys.argv[1],'wb').write(b''.join(v.to_bytes(2,'little') for v in fr))
