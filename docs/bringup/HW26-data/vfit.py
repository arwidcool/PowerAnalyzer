import statistics as s
law=lambda c:((c*2500000>>16)-8501)/.159824+12000
def rd(f):
    R=[l.split(",") for l in open("D:/pio-build/tmp/"+f)]; a={int(c):float(v)*1e6 for c,v,r in R if r.strip()=="10"}; b={int(c):float(v)*1e6 for c,v,r in R if r.strip()=="100"}
    print(f,"100 V minus 10 V range",round(s.mean(b[c]-a[c] for c in a if c in b)),"uV"); return {**a,**b}
A,B,C=rd("vs64d.csv"),rd("vs64e.csv"),{}
pts=[(c,v-law(c)) for D in (A,B,C) for c,v in D.items() if c>=512]
# least squares hat functions, knots every 256
n=251; K=256; H=[[0.]*3 for _ in range(n)]; y=[0.]*n
for c,e in pts:
    k=c//K; f=(c%K)/K
    for i,w in ((k,1-f),(k+1,f)):
        if i<n and w: y[i]+=w*e
    H[k][1]+=(1-f)**2
    if k+1<n: H[k+1][1]+=f*f; H[k][2]+=f*(1-f); H[k+1][0]+=f*(1-f)
x=[0.]*n; cp=[0.]*n; dp=[0.]*n
for i in range(2,n):
    m=H[i][1]-(H[i][0]*cp[i-1] if i>2 else 0); cp[i]=H[i][2]/m; dp[i]=(y[i]-(H[i][0]*dp[i-1] if i>2 else 0))/m
for i in range(n-1,1,-1): x[i]=dp[i]-(cp[i]*x[i+1] if i+1<n else 0)
x[0]=x[1]=x[2]; t=[round(v) for v in x]; print("table",min(t),max(t),"first",t[:6])
open("D:/pio-build/tmp/vt.txt","w").write("\n".join(map(str,t)))
P=lambda c:law(c)+t[c//K]+(t[min(c//K+1,n-1)]-t[c//K])*(c%K)/K
for nme,D in (("D",A),("E",B)):
    for a,b in ((512,49900),(49901,65000)):
        r=sorted(D[c]-P(c) for c in D if a<=c<=b); print(nme,a,"fit sd",round(s.pstdev(r)),"min",[round(q) for q in r[:4]],"max",[round(q) for q in r[-3:]])
