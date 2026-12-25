# forms of the voltage carry-over, scored on left-out points. python fitv2.py
import csv,numpy as np
K=315/65536; S=2.5/65536/.153976; D=[]
for n in 'abcde':
    for r in csv.reader(open(f'kv-{n}.csv')):
        x,I,i,v,s1,s2=map(float,r); raw=(v+K*i)/(1+K); D.append((x,i,raw,s2/S-raw))
D=np.array(D); xs=np.unique(D[:,0]); u=np.concatenate([np.arange(0,13,2.),[12.5,12.8,13.1,13.4,13.7,14,14.4,15]]); u=np.unique(u)
def hat(x,kn):
    B=np.zeros((len(x),len(kn))); 
    for j in range(len(kn)): e=np.zeros(len(kn)); e[j]=1; B[:,j]=np.interp(x,kn,e)
    return B
def d2(n,w): 
    R=np.zeros((max(n-2,0),n)); 
    for i in range(n-2): R[i,i:i+3]=[1,-2,1]
    return R*w
up=np.maximum(D[:,2]-D[:,1],0)/65536; dn=np.maximum(D[:,1]-D[:,2],0)/65536; lowI=np.exp(-np.maximum(D[:,1]-1300,0)/3000.)
Bv=hat(D[:,0],u); nv=len(u); kw=np.array([1,2,4,6,8,10,12.,13.,14,15]); Bw=hat(D[:,0],kw)
iu=np.array([0,1500,4000,10500,20700,32500,45100.])
def model(parts,reg):
    A=np.hstack(parts); R=np.zeros((0,A.shape[1])); o=0
    for p,w in zip(parts,reg):
        r=d2(p.shape[1],w); z=np.zeros((len(r),A.shape[1])); z[:,o:o+p.shape[1]]=r; R=np.vstack([R,z]); o+=p.shape[1]
    return A,np.vstack([R,1e-3*np.eye(A.shape[1])])
def score(name,parts,reg):
    A,R=model(parts,reg); y=D[:,3]; f=lambda m: np.linalg.lstsq(np.vstack([A[m],R]),np.concatenate([y[m],np.zeros(len(R))]),rcond=None)[0]
    al=np.ones(len(y),bool); e=(y-A@f(al))*S*1e3; cv=[]
    for i in range(len(y)): m=al.copy(); m[i]=False; cv.append((y[i]-A[i]@f(m))*S*1e3)
    cv=np.array(cv); print(f'{name:34s} {A.shape[1]:3d} numbers  fit rms {e.std():.2f} worst {abs(e).max():.2f}   left out rms {cv.std():.2f} worst {abs(cv).max():.2f} mV',flush=True)
    return cv
a=lambda q,B:B*q[:,None]
score('one k for all (as now) + A(V)',[Bv,(up-dn)[:,None]],[.3,0])
score('k(V) + A(V)',[Bv,a(up-dn,Bv)],[.3,30])
score('up(V), down + A(V)',[Bv,a(up,Bv),a(dn,Bw)],[.3,30,30])
score('up, down, low current + A(V)',[Bv,a(up,Bv),a(dn,Bw),lowI[:,None]],[.3,30,30,0])
score('up, down, low current(V) + A(V)',[Bv,a(up,Bv),a(dn,Bw),a(lowI,Bw)],[.3,30,30,1])
c=score('same + bend of up',[Bv,a(up,Bv),a(dn,Bw),a(lowI,Bw),a(up**2,Bw)],[.3,30,30,1,30])
for i in np.argsort(-abs(c))[:8]: print('  ',D[i,0],'V I',round(D[i,1]),round(c[i],2))
