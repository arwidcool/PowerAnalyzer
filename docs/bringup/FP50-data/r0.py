from lib import *
for c in ['*IDN?','OUTP?','VOLT?','CURR?','VOLT:PROT?','SENS:CURR:RANG?','SENS:CURR:RANG:AUTO?','SENS:CURR:HIDE?','SYST:RSEN?','OUTP:DISC?','SYST:FAUL?','SYST:PAN?','SYST:HARD?','SOUR:SEQ?','SYST:REC?','SYST:SETT:COUN?','SENS:APER?','MEAS?','SYST:ERR?']: log(c,q(c))
for c in ['ui','help','panel','protect','settings','logic','relay','faults']: print('>>',c); print(con(c,1.2))
