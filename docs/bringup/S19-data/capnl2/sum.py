# capnl2 VERB outputs side by side: rms over records of each group (each record left out of its own fit), nA
import sys,re,numpy as np
NEW='N1 O2 O3 P1 Q1 R1 T1'.split(); C=[5,6,7,8,9,10,11,16]; H=['.2-.4','.4-.8','.8-1.5','1.5-3','3-6','6-12','12-25','SAME']
def cells(l):
    b=l[12:]; o=[]
    for t in re.findall(r'(\d+)/(\d+)|\s(-)(?=\s)',b): o.append((float(t[0]),) if t[0] else None)
    return o
def secs(f):
    S=[];cur=None
    for l in open(f,encoding='utf-8'):
        if re.match(r'^\S.*\[\d+ terms\]',l): cur={'n':l.split('  [')[0],'k':l.split('[')[1].split()[0],'r':{}}; S.append(cur)
        elif l.startswith('BOARD'): cur={'n':'BOARD','k':'','r':{}}; S.append(cur)
        elif l.startswith('NOISE'): cur=None
        elif cur is not None and re.match(r'^  \S+ ',l) and not l.startswith('  a'):
            n=l.split()[0]; cur['r'][n]=l
    return S
def val(l):
    b=l[12:].split('  T')[0]; toks=[];  # fixed 10 wide cells, overflow glued: split by regex
    for m in re.finditer(r'(\d+)/(\d+)|(-)',b): toks.append(m)
    return toks
print('%-64s %s | %s'%('spec (terms)','  '.join('%6s'%h for h in H),'old records with these windows'))
for f in sys.argv[1:]:
    for s in secs(f):
        out=[]
        for grp in (lambda n:n in NEW,lambda n:n not in NEW):
            a={c:[] for c in C}
            for n,l in s['r'].items():
                if not grp(n): continue
                b=l[12:].split('  T')[0]; parts=re.findall(r'\d+/\d+|-',b)
                if len(parts)!=20: continue
                for c in C:
                    if parts[c]!='-': a[c].append(float(parts[c].split('/')[0]))
            out.append('  '.join('%6.0f'%np.sqrt(np.mean(np.square(a[c]))) if a[c] else '     -' for c in C))
        print('%-64s %s | %s'%((f.split('.')[0]+' '+s['n'].replace('10,30,100,400,2000,10000','L').replace('30,150,700,3000,15000,100000','K')+' '+s['k'])[-64:],out[0],out[1]))
