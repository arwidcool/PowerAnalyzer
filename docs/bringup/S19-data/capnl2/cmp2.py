import re,sys
W="5-15 15-30 30-60 60-100 .1-.2 .2-.4 .4-.8 .8-1.5 1.5-3 3-6 6-12 12-25 25-50 50-100 SAME<1 SAME1-3 SAME>3 SH5-30 SH30+ ENDtable".split()
def rd(f):
    B=[];cur=None
    for l in open(f):
        if l.startswith(('BOARD','lin:','NOISE','C+','T+','creep','S+')): cur={'n':l.strip()};B.append(cur)
        elif cur is not None and '  T' in l and l.startswith('  '):
            r=l[12:].rstrip('\n').split('  T')[0]; cur[l[:12].strip()]=[r[i*10:i*10+10].strip() for i in range(20)] if len(r)==200 else re.findall(r'\d+/\d+|-',r)
        elif cur is not None and 'noise at rest' in l: cur['noise']=l.strip()
    return B
first=True
for f in sys.argv[1:]:
    B=rd(f);b,n=B[0],B[-1];print('##',f,n['n'][:110],'|',n.get('noise'))
    for k in ('all','after 20 s'):
        print('  ',k,'  '.join(f'{W[i]} {b[k][i]}>{n[k][i]}' for i in (2,4,5,6,7,8,9,14,15,16,18,19)))
    for r in b:
        if r in('n','noise') or len(b[r])!=20 or len(n[r])!=20: continue
        for i in range(6,20):
            x,y=b[r][i],n[r][i]
            if '/' in x and '/' in y and float(y.split('/')[0])>max(float(x.split('/')[0])*1.1,float(x.split('/')[0])+15): print('     worse',r,W[i],x,'>',y)
