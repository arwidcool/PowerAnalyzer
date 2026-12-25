import numpy as np,struct
T={"FS8":[13255158,129132630,144801932,159514948],"FL8":[132049588],"FS3":[48055544],"FS6":[143631470]}
for nm,ss in T.items():
    m=np.memmap(f"D:/pio-build/raw/raw-{nm}-1223.bin",np.uint8,"r")
    for s in ss:
        k=s//2048; h=struct.unpack("<22I",bytes(m[k*6232:k*6232+88])); h0=struct.unpack("<22I",bytes(m[0:88]))
        print(nm,s,"frame number mod ring:",(h[5]+s%2048)%16384,"steady count",(h[5]-h0[5])-k*2048,"fields",h[3:14],h[15:20],flush=True)
