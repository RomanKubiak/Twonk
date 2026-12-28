"""Machinedrum kits out of a sysex dump: machine numbers and the 24 knobs of each of the 16 tracks."""
import sys,collections
NAME={0:'GND --',1:'GND SN',2:'GND NS',3:'GND IM'}
for a,p,l in((16,'TRX','BD SD XT CP RS CB CH OH CY MA CL XC B2'),(32,'EFM','BD SD XT CP RS CB HH CY'),(48,'E12','BD SD HT LT CP RS CB CH OH RC CC BR TA TR SH BC'),(64,'P-I','BD SD MT ML MA RS RC CC HH'),(80,'INP','GA GB FA FB EA EB')):
  for i,n in enumerate(l.split()):NAME[a+i]=p+' '+n
def un7(b):
  o=bytearray()
  for i in range(0,len(b),8):
    g=b[i:i+8]
    for k,x in enumerate(g[1:]):o.append(x|(((g[0]>>(6-k))&1)<<7))
  return bytes(o)
def kits(path):
  for m in open(path,'rb').read().split(b'\xf0')[1:]:
    m=b'\xf0'+m
    if m[6]!=0x52:continue
    body=m[9:-5];ck=(m[-5]<<7)|m[-4];ok=(sum(body)&0x3fff)==ck
    mod=un7(m[426:426+74])[:64]
    yield dict(pos=m[9],name=bytes(c for c in m[10:26] if 32<=c<127).decode().strip(),ver=(m[7],m[8]),ok=ok,knob=[list(m[26+24*t:50+24*t]) for t in range(16)],level=list(m[410:426]),machine=[int.from_bytes(mod[4*t:4*t+4],'big') for t in range(16)])
if __name__=='__main__':
  K=list(kits(sys.argv[1]));print(len(K),'kits, versions',set(k['ver'] for k in K),'checksums good',sum(k['ok'] for k in K))
  print([k['name'] for k in K]);k=K[0];print(k['machine'],k['knob'][0],k['level'])
  c=collections.Counter(NAME.get(m&0xff,'?%x'%m) for k in K for m in k['machine']);print(c.most_common())
  print('high bits',collections.Counter(m>>8 for k in K for m in k['machine']).most_common(5))
