import subprocess,json,sys
OX=7.01; OY=8.4
OUT="G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/rework-guide/img/"
# name: (xa,xb,ytop,ybot,dpi)  mil
REG={
 'board':(-330,4000,260,-4300,330),
 'A':(1950,2310,-2740,-3010,2400),
 'B1':(3330,3700,-2880,-3230,2400),
 'Bw':(2940,3560,-2200,-3200,1500),
 'B2':(3330,3700,-2440,-2780,2400),
 'C1':(3600,3930,-2100,-2370,2800),
 'C2':(3590,3937,-2340,-2700,2600),
 'Dw':(3100,3800,-1930,-2650,1300),
 'R42':(2900,3100,-2190,-2360,4000),
}
def crop(name):
    xa,xb,yt,yb,dpi=REG[name]
    k=dpi/25.4
    x=int((xa*0.0254+OX)*k); y=int((-yt*0.0254+OY)*k)
    w=int((xb-xa)*0.0254*k); h=int((yt-yb)*0.0254*k)
    out=OUT+name
    subprocess.run(['pdftoppm','-r',str(dpi),'-f','13','-l','13','-x',str(x),'-y',str(y),'-W',str(w),'-H',str(h),'-png','-singlefile','board.pdf',out],stderr=subprocess.DEVNULL)
    print(name,w,h)
for n in (sys.argv[1:] or REG): crop(n)
