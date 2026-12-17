import sys, wave, numpy as np
w=wave.open(sys.argv[1]); n=w.getnframes()
x=np.frombuffer(w.readframes(n),dtype="<i2").reshape(-1,2).astype(float)/32768
x=x[int(44100*float(sys.argv[3])) if len(sys.argv)>3 else 0:]
l,r=x[:,0],x[:,1]; mono=(l+r)/2
print("%-30s peak %.3f  rms %6.1f dB  L/R corr %+.2f  mono loss %4.1f dB"%(sys.argv[2], np.abs(x).max(), 20*np.log10(np.sqrt((x**2).mean())+1e-12), np.corrcoef(l,r)[0,1], -20*np.log10(np.sqrt((mono**2).mean())/np.sqrt((x**2).mean())+1e-12)))
