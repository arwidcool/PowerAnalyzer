# from the recordings kv-*: current readings 1 and 2 after a voltage reading against the later ones (codes). python carry2.py
import glob,re,numpy as np,csv
rows=[]
for p in sorted(glob.glob('D:/pio-build/raw/kv-1223-*.bin')):
    b=np.fromfile(p,np.uint8); F=6232; m=len(b)//F; a=b[:m*F].reshape(m,F)
    c=a[:,88:4184].copy().view('<u2').astype(float); f=a[:,4184:]; k=f&7; ok=(f&0x30)==0
    L=((f>>5)&6)|((f>>3)&1)
    # position since the last V inside each frame; a pause resets
    pos=np.full(k.shape,99); cur=np.full(m,99)
    for j in range(k.shape[1]):
        cur=np.where(k[:,j]==3,0,cur+1); cur=np.where((L[:,j]>0)&(k[:,j]!=3),50,cur); pos[:,j]=cur
    I=ok&(k<3); V=c[ok&(k==3)].mean(); ref=c[I&(pos>=3)&(pos<40)].mean()
    d1=c[I&(pos==1)].mean()-ref; d2=c[I&(pos==2)].mean()-ref; d3=c[I&(pos==3)].mean()-c[I&(pos==4)].mean()
    sd=c[I&(pos==1)].std()/np.sqrt((I&(pos==1)).sum())
    rows.append((V,ref,d1,d2,d3,sd,int(k[I].min()),p[-14:]))
rows.sort(key=lambda r:(round(r[0]/800),r[1]))
print(len(rows),'files; V code, I code, after 1, after 2, 3 against 4, sd')
w=csv.writer(open('carry2.csv','w',newline='')); w.writerows(rows)
for r in rows: print(f'{r[0]*2.5/65536/.153976:5.1f} V r{r[6]} I {r[1]:6.0f}  {r[2]:+7.2f} {r[3]:+7.2f} {r[4]:+6.2f}  sd {r[5]:.2f}')
