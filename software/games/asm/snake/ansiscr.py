#!/usr/bin/env python3
# rend la sortie ANSI du simulateur (ESC[r;cH, ESC[2J, ESC[?25l/h) sous forme d'ecran 24x80
import sys,re
d=sys.stdin.buffer.read().decode('latin1')
scr=[[' ']*80 for _ in range(24)]; r=c=0; i=0
while i<len(d):
    ch=d[i]
    if ch=='\x1b' and d[i+1:i+2]=='[':
        m=re.match(r'\x1b\[([?0-9;]*)([A-Za-z])',d[i:])
        if not m: i+=1; continue
        a,cmd=m.groups(); i+=m.end()
        if cmd=='H':
            p=a.split(';') if a else []
            r=int(p[0])-1 if p and p[0] else 0; c=int(p[1])-1 if len(p)>1 and p[1] else 0
        elif cmd=='J': scr=[[' ']*80 for _ in range(24)]
        continue
    i+=1
    if ch=='\r': c=0
    elif ch=='\n': r=min(r+1,23)
    elif ch>=' ' and r<24 and c<80: scr[r][c]=ch; c+=1
print("\n".join("".join(x).rstrip() for x in scr).rstrip())
