#!/usr/bin/env python3
"""
gen_sch.py -- groovecan 8-channel mixer, one stereo output

KiCad 9 (.kicad_sch, version 20250114), LABEL-ONLY connectivity, 1.27mm grid.
Same house style as wavefolder/gen_sch.py: every IC is ONE generic DIP/SO block
symbol carrying all physical pins, footprint on that single instance, and all
connectivity is purely by local labels sitting on pin endpoints.

Topology
--------
  8 mono line inputs.  Each channel has TWO AD8403 RDAC channels controlled by
  the RPi3B over SPI: a LEVEL pot and a PAN pot (per-channel pan -> 4x AD8403).
  Signal path, per channel:
      IN jack -> Cin (block) -> biased to VREF(=2.5V) -> LEVEL pot (A=sig,
      B=VREF, W=wiper) -> unity buffer -> PAN pot wiper; pan pot ends A/B feed
      the L and R summing busses through series resistors.
  Two inverting summing amps (virtual ground held at VREF) collapse the 8 pan
  contributions into L and R, which are AC-coupled into the PGA2311U stereo
  master volume.  PGA2311U outputs form the one stereo output.

Rails / logic
-------------
  Analog +/-5V (op-amps and PGA2311 run ground-referenced); the AD8403 pots run
  single-supply 0..+5V, so audio is biased to mid-rail (2.5V) only while it is
  inside the pots and the summing nodes, then AC-coupled back to ground before
  the PGA2311.  RPi3B GPIO is 3.3V: both parts accept it directly (AD8403 VIH =
  2.4V @ VDD=5, PGA2311 VIH = 2.0V).  The 5V SDO outputs are NOT routed back to
  the Pi (that would push 5V into a 3.3V input); no readback is used.

SPI wiring
----------
  SCLK + MOSI shared by everything.  The four AD8403 are daisy-chained
  (SDOn -> SDIn+1) under one chip-select CS_POT; the PGA2311 has its own CS_PGA.
  RS (reset), SHDN, MUTE, ZCEN have pull-ups to their safe state; RST and MUTE
  are also brought to the header for optional GPIO control.
"""
import uuid, csv

GRID    = 1.27
ROOT    = str(uuid.uuid4())
PROJECT = "groovecan_mixer"
NCH     = 8
def uid(): return str(uuid.uuid4())
def ong(v): return round(round(v/GRID)*GRID, 4)

# ---- footprints ------------------------------------------------------------
FP = {
 "R":   "Resistor_SMD:R_1206_3216Metric",
 "C":   "Capacitor_SMD:C_1206_3216Metric",   # ceramic 100n / 1u / 10u (non-pol)
 "CF":  "Capacitor_SMD:C_1206_3216Metric",   # 1u coupling (X7R)
 "CP":  "Capacitor_Tantalum_SMD:CP_EIA-3216-18_Kemet-A",  # 10u tantalum, pin1 = +
 "TB2": "TerminalBlock:TerminalBlock_MaiXu_MX126-5.0-02P_1x02_P5.00mm",
 "TB3": "TerminalBlock:TerminalBlock_MaiXu_MX126-5.0-03P_1x03_P5.00mm",
 "HDR": "Connector_PinHeader_2.54mm:PinHeader_2x05_P2.54mm_Vertical",
 "AD8403":  "Package_SO:SOIC-24W_7.5x15.4mm_P1.27mm",   # AD8403ARZ
 "PGA2311": "Package_SO:SOIC-16W_7.5x10.3mm_P1.27mm",   # PGA2311U
 "TL074":   "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm",     # TL074CDR
}

# ---- generic DIP/SO block: pad number -> (dx,dy,angle), symbol y-up ---------
def dip(k):
    """k pins per side. pin 1 top-left down to k bottom-left, k+1 bottom-right
    up to 2k top-right -- matches DIP/SOIC pad numbering and the footprints."""
    ys=[2.54*((k-1)/2.0 - i) for i in range(k)]
    m={}
    for i in range(k): m[str(i+1)]   = (-7.62, round(ys[i],4),   0)   # left 1..k
    for i in range(k): m[str(2*k-i)] = ( 7.62, round(ys[i],4), 180)   # right 2k..k+1
    return m
DIP24, DIP16, DIP14 = dip(12), dip(8), dip(7)

# ---- two-terminal + connector symbols: pad -> (dx,dy,angle) -----------------
SYM = {
 "R":   {"1":(0, 3.81,270), "2":(0,-3.81, 90)},
 "C":   {"1":(0, 3.81,270), "2":(0,-3.81, 90)},
 "CP":  {"1":(0, 3.81,270), "2":(0,-3.81, 90)},   # pin 1 = + (anode)
 "TB2": {"1":(-7.62, 1.27,0), "2":(-7.62,-1.27,0)},
 "TB3": {"1":(-7.62, 2.54,0), "2":(-7.62,0,0), "3":(-7.62,-2.54,0)},
 # 2x5 header, odd pins left / even right, 1-2 top row down to 9-10
 "HDR": {str(n):(-7.62 if n%2 else 7.62, round(5.08-2.54*((n-1)//2),4),
                 0 if n%2 else 180) for n in range(1,11)},
 "AD8403":  DIP24,
 "PGA2311": DIP16,
 "TL074":   DIP14,
}
# a 2-terminal R/C and the connectors use a value symbol; ICs use their name.
TWO = {"R","C","CP","TB2","TB3","HDR"}

# ---- TL074 section/power pads ----------------------------------------------
TL074_S=[{"out":"1","-":"2","+":"3"},{"out":"7","-":"6","+":"5"},
         {"out":"8","-":"9","+":"10"},{"out":"14","-":"13","+":"12"}]
TL074_P={"V+":"4","V-":"11"}
OPAMP_POS=[(285,70),(285,150),(285,230)]   # where TL074 chips get dropped

# ---- lib_symbol emitters (KiCad 9 style, copied from wavefolder) ------------
def _pin(num,dx,dy,ang):
    return (f'\t\t\t\t(pin passive line (at {dx} {dy} {ang}) (length 2.54)\n'
            f'\t\t\t\t\t(name "~" (effects (font (size 1.27 1.27))))\n'
            f'\t\t\t\t\t(number "{num}" (effects (font (size 1.27 1.27)))))')
def _libsym(name, pins, halfh, halfw=5.08):
    L=[f'\t\t(symbol "gm:{name}"',
       '\t\t\t(pin_numbers (hide yes))',
       '\t\t\t(pin_names (offset 0) (hide yes))',
       '\t\t\t(exclude_from_sim no)\n\t\t\t(in_bom yes)\n\t\t\t(on_board yes)',
       f'\t\t\t(property "Reference" "U" (at 0 {halfh+1.27} 0) (effects (font (size 1.27 1.27))))',
       f'\t\t\t(property "Value" "{name}" (at 0 {-halfh-1.27} 0) (effects (font (size 1.27 1.27))))',
       '\t\t\t(property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       '\t\t\t(property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       '\t\t\t(property "Description" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       f'\t\t\t(symbol "{name}_0_1"',
       f'\t\t\t\t(rectangle (start {-halfw} {halfh}) (end {halfw} {-halfh}) (stroke (width 0.254) (type default)) (fill (type none))))',
       f'\t\t\t(symbol "{name}_1_1"']
    for num,dx,dy,ang in pins: L.append(_pin(num,dx,dy,ang))
    L.append('\t\t\t)')
    L.append('\t\t\t(embedded_fonts no)')
    L.append('\t\t)')
    return "\n".join(L)
def libsym(name):
    pm=SYM[name]
    pins=[(num,dx,dy,ang) for num,(dx,dy,ang) in
          sorted(pm.items(), key=lambda kv:int(kv[0]))]
    half=max(abs(dy) for _,dy,_ in pm.values())+1.27
    return _libsym(name, pins, half)

# ---- design model ----------------------------------------------------------
class D:
    def __init__(s):
        s.inst=[]; s.labels=[]; s.net={}; s.bom={}; s.usedlib=set()
        s.chips=[]; s.uc=0
    def _lab(s,net,x,y,ref,pad):
        x,y=ong(x),ong(y)
        assert abs(x/GRID-round(x/GRID))<1e-6 and abs(y/GRID-round(y/GRID))<1e-6,(ref,pad,x,y)
        s.labels.append((net,x,y)); s.net.setdefault(net,[]).append((ref,pad))
    def place(s,ref,sym,value,x,y,fp=None):
        x,y=ong(x),ong(y); fp=fp or FP[sym]; s.usedlib.add(sym)
        pins=list(SYM[sym].keys())
        s.inst.append((ref,sym,value,fp,x,y,pins)); s.bom[ref]=(fp,value,sym)
        def attach(pin,net):
            dx,dy,_=SYM[sym][pin]; s._lab(net,x+dx,y-dy,ref,pin)
        return attach
    # ---- TL074 op-amp pool ----
    def _newchip(s):
        s.usedlib.add("TL074"); i=len(s.chips); x,y=ong(OPAMP_POS[i][0]),ong(OPAMP_POS[i][1])
        ref=f"U{20+i}"                        # U20.. keep op-amps out of IC refs
        chip={"ref":ref,"x":x,"y":y,"used":0}
        s.chips.append(chip); s.bom[ref]=(FP["TL074"],"TL074",'TL074')
        s.inst.append((ref,"TL074","TL074",FP["TL074"],x,y,list(DIP14.keys())))
        for nm,net in (("V+","+5V"),("V-","-5V")):
            dx,dy,_=DIP14[TL074_P[nm]]; s._lab(net,x+dx,y-dy,ref,TL074_P[nm])
        return chip
    def opamp(s):
        chip=next((c for c in s.chips if c["used"]<4),None) or s._newchip()
        sec=TL074_S[chip["used"]]; chip["used"]+=1
        def attach(pin,net):
            pad=sec[pin]; dx,dy,_=DIP14[pad]; s._lab(net,chip["x"]+dx,chip["y"]-dy,chip["ref"],pad)
        return attach
    # ---- AD8403: attach a net to a physical pad -----
    def ad(s,ref,x,y):
        x,y=ong(x),ong(y); s.usedlib.add("AD8403")
        s.inst.append((ref,"AD8403","AD8403 10k",FP["AD8403"],x,y,list(DIP24.keys())))
        s.bom[ref]=(FP["AD8403"],"AD8403 10k","AD8403")
        def attach(pad,net):
            dx,dy,_=DIP24[pad]; s._lab(net,x+dx,y-dy,ref,pad)
        return attach
    def pga(s,ref,x,y):
        x,y=ong(x),ong(y); s.usedlib.add("PGA2311")
        s.inst.append((ref,"PGA2311","PGA2311U",FP["PGA2311"],x,y,list(DIP16.keys())))
        s.bom[ref]=(FP["PGA2311"],"PGA2311U","PGA2311")
        def attach(pad,net):
            dx,dy,_=DIP16[pad]; s._lab(net,x+dx,y-dy,ref,pad)
        return attach

d=D()

# AD8403 RDAC pad map: rdac -> (A, W, B) physical pads
RDAC={1:("23","22","24"), 2:("3","4","2"), 3:("19","18","20"), 4:("7","8","6")}
AGNDS=["1","5","9","17","21"]   # AGND1..4 + DGND -> all to GND

def ad8403_common(a):
    for p in AGNDS: a(p,"GND")
    a("16","+5V"); a("14","SCLK"); a("11","CS_POT"); a("15","RST"); a("10","SHDN")

# ---- 4x AD8403: U1/U2 level (ch1-4, ch5-8), U3/U4 pan (ch1-4, ch5-8) --------
AD_POS={"U1":(150,70),"U2":(150,150),"U3":(150,230),"U4":(150,310)}
aU={r:d.ad(r,*AD_POS[r]) for r in ("U1","U2","U3","U4")}
for r in ("U1","U2","U3","U4"): ad8403_common(aU[r])
# daisy chain MOSI -> U1 -> U2 -> U3 -> U4 -> (unused)
aU["U1"]("12","MOSI");  aU["U1"]("13","SDO_1")
aU["U2"]("12","SDO_1"); aU["U2"]("13","SDO_2")
aU["U3"]("12","SDO_2"); aU["U3"]("13","SDO_3")
aU["U4"]("12","SDO_3"); aU["U4"]("13","MISO_POT_NC")
# level pots: A=channel input, W=level wiper, B=VREF
for ch in range(1,9):
    chip="U1" if ch<=4 else "U2"; rd=((ch-1)%4)+1; A,W,B=RDAC[rd]
    aU[chip](A,f"IN{ch}"); aU[chip](W,f"WLEV{ch}"); aU[chip](B,"VREF")
# pan pots: W=buffered level signal, A->LBUS series, B->RBUS series
for ch in range(1,9):
    chip="U3" if ch<=4 else "U4"; rd=((ch-1)%4)+1; A,W,B=RDAC[rd]
    aU[chip](W,f"BLEV{ch}"); aU[chip](A,f"PANA{ch}"); aU[chip](B,f"PANB{ch}")

# ---- per-channel: input jack, coupling cap, bias, buffer, pan series R ------
for ch in range(1,9):
    i=ch-1; y=30+i*17
    j=d.place(f"J{ch}","TB2",f"IN{ch}",20,y);         j("1",f"RAWIN{ch}"); j("2","GND")
    c=d.place(f"Cin{ch}","C","1u",40,y,fp=FP["CF"]);  c("1",f"RAWIN{ch}"); c("2",f"IN{ch}")
    r=d.place(f"Rb{ch}","R","100k",54,y);             r("1",f"IN{ch}");    r("2","VREF")
    b=d.opamp();  b("+",f"WLEV{ch}"); b("-",f"BLEV{ch}"); b("out",f"BLEV{ch}")  # unity buffer
    rl=d.place(f"RpL{ch}","R","4k7",440,40+i*15); rl("1",f"PANA{ch}"); rl("2","LBUS")
    rr=d.place(f"RpR{ch}","R","4k7",465,40+i*15); rr("1",f"PANB{ch}"); rr("2","RBUS")

# ---- L / R summing amps (inverting, virtual ground pinned to VREF) ----------
sumL=d.opamp(); sumL("+","VREF"); sumL("-","LBUS"); sumL("out","LSUM")
sumR=d.opamp(); sumR("+","VREF"); sumR("-","RBUS"); sumR("out","RSUM")
r=d.place("RfL","R","10k",500,55);  r("1","LBUS"); r("2","LSUM")
r=d.place("RfR","R","10k",500,95);  r("1","RBUS"); r("2","RSUM")

# ---- AC-couple mix busses into the PGA2311U stereo master -------------------
c=d.place("CcL","C","1u",430,300,fp=FP["CF"]); c("1","LSUM"); c("2","PGAIN_L")
c=d.place("CcR","C","1u",430,320,fp=FP["CF"]); c("1","RSUM"); c("2","PGAIN_R")
p=d.pga("U9",380,315)
p("1","ZCEN"); p("2","CS_PGA"); p("3","MOSI"); p("4","+5V"); p("5","GND")
p("6","SCLK"); p("7","MISO_PGA_NC"); p("8","MUTE")
p("9","PGAIN_R"); p("10","GND"); p("11","PGAOUT_R"); p("12","+5V")
p("13","-5V"); p("14","PGAOUT_L"); p("15","GND"); p("16","PGAIN_L")

# ---- stereo output: DC-block + bleed resistor + one 3-way terminal block ----
c=d.place("CoL","C","10u",480,300); c("1","PGAOUT_L"); c("2","OUTL")  # ~0V bias -> ceramic
c=d.place("CoR","C","10u",480,320); c("1","PGAOUT_R"); c("2","OUTR")
r=d.place("RoL","R","100k",498,300); r("1","OUTL"); r("2","GND")
r=d.place("RoR","R","100k",498,320); r("1","OUTR"); r("2","GND")
o=d.place("JOUT","TB3","STEREO OUT",540,312); o("1","OUTL"); o("2","GND"); o("3","OUTR")

# ---- VREF = +5V/2, buffered -------------------------------------------------
r=d.place("Rv1","R","10k",600,40); r("1","+5V");    r("2","VREFRAW")
r=d.place("Rv2","R","10k",600,70); r("1","VREFRAW"); r("2","GND")
c=d.place("Cvr","CP","10u",615,55); c("1","VREFRAW"); c("2","GND")   # + on VREFRAW
vb=d.opamp(); vb("+","VREFRAW"); vb("-","VREF"); vb("out","VREF")

# ---- power entry (+/-5V) + bulk; SPI header to the RPi3B --------------------
pw=d.place("JPWR","TB3","PWR +5/GND/-5",560,60); pw("1","+5V"); pw("2","GND"); pw("3","-5V")
c=d.place("Cb1","CP","10u",582,55); c("1","+5V"); c("2","GND")   # + on +5V
c=d.place("Cb2","CP","10u",582,85); c("1","GND"); c("2","-5V")   # + on GND (cathode to -5V)
# 2x5 header: 1,2=+5  3,4=GND  5=SCLK 6=MOSI  7=CS_POT 8=CS_PGA  9=RST 10=MUTE
h=d.place("JSPI","HDR","RPi3B SPI",600,150)
for n,net in ((1,"+5V"),(2,"+5V"),(3,"GND"),(4,"GND"),(5,"SCLK"),(6,"MOSI"),
              (7,"CS_POT"),(8,"CS_PGA"),(9,"RST"),(10,"MUTE")):
    h(str(n),net)

# ---- pull-ups: safe default states -----------------------------------------
for k,(ref,net) in enumerate([("RuRST","RST"),("RuSHD","SHDN"),("RuMUT","MUTE"),
                              ("RuZCE","ZCEN"),("RuCSP","CS_POT"),("RuCSG","CS_PGA")]):
    r=d.place(ref,"R","10k",640,40+k*14); r("1","+5V"); r("2",net)

# ---- decoupling: 100n per supply pin of every IC ---------------------------
decoup=[("CdA1","+5V"),("CdA2","+5V"),("CdA3","+5V"),("CdA4","+5V"),  # AD8403 VDD
        ("CdO1","+5V"),("CdO1n","-5V"),("CdO2","+5V"),("CdO2n","-5V"),
        ("CdO3","+5V"),("CdO3n","-5V"),                               # TL074 +/-
        ("CdPd","+5V"),("CdPa","+5V"),("CdPan","-5V")]                # PGA VD/VA+/VA-
for k,(ref,rail) in enumerate(decoup):
    c=d.place(ref,"C","100n",690,30+k*12); c("1",rail); c("2","GND")

# ---- tie any spare op-amp section as a VREF follower (no oscillation) -------
for c in d.chips:
    while c["used"]<4:
        sec=TL074_S[c["used"]]; c["used"]+=1
        for pin,net in (("+","VREF"),("-",f'{c["ref"]}_SPARE'),("out",f'{c["ref"]}_SPARE')):
            pad=sec[pin]; dx,dy,_=DIP14[pad]; d._lab(net,c["x"]+dx,c["y"]-dy,c["ref"],pad)

# ---- emit ------------------------------------------------------------------
def prop(name,val,x,y,hide=False):
    h=" (hide yes)" if hide else ""
    return f'\t\t(property "{name}" "{val}" (at {x} {y} 0) (effects (font (size 1.27 1.27)){h}))'
def emit():
    L=['(kicad_sch','\t(version 20250114)','\t(generator "eeschema")','\t(generator_version "9.0")',
       f'\t(uuid "{ROOT}")','\t(paper "A1")','\t(lib_symbols']
    for n in sorted(d.usedlib): L.append(libsym(n))
    L.append('\t)')
    for ref,sym,value,fp,x,y,pins in d.inst:
        L.append('\t(symbol')
        L.append(f'\t\t(lib_id "gm:{sym}")')
        L.append(f'\t\t(at {x} {y} 0)\n\t\t(unit 1)\n\t\t(exclude_from_sim no)\n\t\t(in_bom yes)\n\t\t(on_board yes)\n\t\t(dnp no)')
        L.append(f'\t\t(uuid "{uid()}")')
        L.append(prop("Reference",ref,x,y-8.89))
        L.append(prop("Value",value,x,y+8.89))
        L.append(prop("Footprint",fp,x,y,hide=True))
        L.append(prop("Datasheet","",x,y,hide=True))
        L.append(prop("Description","",x,y,hide=True))
        for p in pins: L.append(f'\t\t(pin "{p}" (uuid "{uid()}"))')
        L.append(f'\t\t(instances (project "{PROJECT}" (path "/{ROOT}" (reference "{ref}") (unit 1))))')
        L.append('\t)')
    for net,x,y in d.labels:
        L.append(f'\t(label "{net}" (at {x} {y} 0) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid "{uid()}"))')
    L.append('\t(sheet_instances\n\t\t(path "/"\n\t\t\t(page "1")\n\t\t)\n\t)')
    L.append('\t(embedded_fonts no)'); L.append(')')
    return "\n".join(L)

# every pin endpoint must be unique: two pins on the same point are joined by
# KiCad whatever their labels say.
def pin_points():
    pts={}
    for ref,sym,value,fp,x,y,pins in d.inst:
        for pad,(dx,dy,_) in SYM[sym].items():
            pts.setdefault((ong(x+dx),ong(y-dy)),[]).append(f"{ref}.{pad}")
    return {k:v for k,v in pts.items() if len(v)>1}
clash=pin_points()
for (x,y),v in sorted(clash.items()): print(f"PIN COLLISION at ({x},{y}): {' '.join(v)}")
assert not clash, f"{len(clash)} pin collisions - fix the placement coordinates"

open(f"{PROJECT}.kicad_sch","w").write(emit())
with open(f"{PROJECT}_netlist.txt","w") as f:
    f.write(f"groovecan 8-channel mixer, stereo out\n"
            f"{len(d.net)} nets, {len(d.bom)} parts, {len(d.labels)} labels\n\n")
    for net in sorted(d.net):
        f.write(f"{net:14s}: "+", ".join(f'{r}.{p}' for r,p in d.net[net])+"\n")
with open(f"{PROJECT}_bom.csv","w",newline="") as f:
    w=csv.writer(f); w.writerow(["Ref","Value","Footprint"])
    for ref in sorted(d.bom): w.writerow([ref,d.bom[ref][1],d.bom[ref][0]])

# minimal project file so it opens as a KiCad project
open(f"{PROJECT}.kicad_pro","w").write(
 '{\n  "board": {},\n  "boards": [],\n  "cvpcb": {"equivalence_files": []},\n'
 '  "libraries": {"pinned_footprint_libs": [], "pinned_symbol_libs": []},\n'
 '  "meta": {"filename": "'+PROJECT+'.kicad_pro", "version": 1},\n'
 '  "net_settings": {},\n  "pcbnew": {},\n'
 '  "schematic": {},\n  "sheets": [], "text_variables": {}\n}\n')

print(f"parts={len(d.bom)}  nets={len(d.net)}  labels={len(d.labels)}  "
      f"opamps={len(d.chips)} TL074 ({sum(c['used'] for c in d.chips)}/{4*len(d.chips)} sections)")
