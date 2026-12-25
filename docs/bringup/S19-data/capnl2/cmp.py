# every record, each left out of the fit, against the board's present numbers: which windows get worse
import re,sys
def rows(L):
    d={}
    for l in L:
        m=re.match(r'^  (\S+) +(.*)$',l)
        if not m or m[1] in d: continue
        c=re.findall(r'(-?\d+)/(\d+)',l[4:]); 
        if len(c)>=5:
            cells=[]   # a cell is rms/worst right-aligned in 10; long values run together, so split on the cell grid from the right
            body=l[4+len(m[1])+0:] if 0 else l
            q=re.findall(r'-(?=\s|$)|\d+/\d+',re.sub(r'(\d+/)(\d{5})(?=\d{4,5}/)',r'\1\2 ',l[2+len(m[1]):]))
            cells=[None if x=='-' else int(x.split('/')[0]) for x in q]; d[m[1]]=(cells+[None]*14)[:12]
    return d
W='5-15 15-30 30-60 60-100 .1-.2 .2-.4 .4-.8 .8-1.5 1.5-3 3-6 6-12 12-25'.split()
for w in sys.argv[1:]:
    L=open(f'q_{w}.txt').read().split('\n'); t=[i for i,l in enumerate(L) if 'terms]' in l][0]
    a,b=rows(L[:t]),rows(L[t:]); print('== weight',w,'records',len(b)); tot=0
    for n in b:
        if n not in a: continue
        bad=[f'{W[k]}s {a[n][k]}>{b[n][k]}' for k in range(4,12) if a[n][k] is not None and b[n][k] is not None and b[n][k]>a[n][k]*1.1+3]
        g=sum(1 for k in range(4,12) if a[n][k] and b[n][k] is not None and b[n][k]<a[n][k]*.9-3)
        print(f'{n:8s} better in {g}; worse: {", ".join(bad) or "none"}')
