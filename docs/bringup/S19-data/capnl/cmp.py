import sys,re
L=open(sys.argv[1]).read().split('\n');b={};n={};cur=None;out=[]
for l in L:
    if '   noise at rest' in l: print(l.strip())
    if l.startswith('lin'): print(l[len(l.split()[0]):].strip())
    if l.startswith('BOARD now'): cur=b
    elif l.startswith('BOARD with'): cur=None
    elif re.match(r'(lin|creep)',l): cur=n; print(l.split()[0])
    m=re.match(r'   (\S+) +(.*?)  T(\d+)$',l)
    if cur is not None and m and m[1] not in cur: cur[m[1]]=re.findall(r'n/a|(\d+)/ *(\d+)/ *(\d+)',m[2])
print('rms old>new per window; * = worse by over 10 % and 30 nA')
w=['2-5','5-15','15-30','30-60','60-100','100-200','200-400','400-800','END','S5-30','S30-100','S100-400']
print('%-7s'%''+''.join('%13s'%x for x in w))
for r in b:
    print('%-7s'%r+''.join('%13s'%('-' if not o[1] else '%s>%s%s'%(o[1],q[1],'*' if int(q[1])>1.1*int(o[1])+30 else ' ')) for o,q in zip(b[r],n[r])))
