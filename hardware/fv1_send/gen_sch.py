#!/usr/bin/env python3
"""
gen_sch.py -- groovecan FV-1 effects send

A stereo effects send built around the Spin Semiconductor FV-1 (SPN1001), in the house
style of ../gen_sch.py: KiCad 9 schematic, LABEL-ONLY connectivity on a 1.27 mm grid, every
IC one generic block symbol carrying all its physical pads. All parts SMD, passives 1206.

Signal path (per channel)
-------------------------
  SEND in -- Rser 10k --+-- Cin 1u -- Rin 1k --+-- FV-1 LIN/RIN (biased inside to VDD/2)
                        |                      |
                      Rsh 10k                 Cf 1n C0G
                        |                      |
                       GND                    GND
     the 10k/10k pad takes a 2 Vrms (5.6 Vpp) line down to what the FV-1 takes (2.6 Vpp);
     fit Rser = 0R and leave Rsh off for a -10 dBV source.

  FV-1 LOUT/ROUT -- Cout 3u3 --+-- Rf 1k --+-- WET out          (datasheet figure 1)
                               |           |
                             Rld 10k     Cfo 2n2
                               |           |
                              GND         GND

  WET -- Rmw 10k --+-- MIX out      the wet signal summed passively into a dry line, for an
  DRY -- Rmd 10k --+                output with no input of its own (-6 dB, ~5k source:
                                    load it with 47k or more). Or skip it: WET L/R into two
                                    channels of the groovecan mixer and its AD8403s set the
                                    return level.

Control (from the Pi)
---------------------
  POT0..POT2: MCP4728 quad 12-bit I2C DAC on the Pi's I2C (0x60), run from the 3.3 V rail
              so its outputs span the FV-1's 0..VDD pot range; output D spare to the header.
  S0..S2:     program select, to the header (Pi GPIO, 3.3 V ONLY - the FV-1's inputs take
              no more than VDD + 0.5 V, so not a 5 V MCP23017), 10k pull-downs: program 0.
  T0:         0 = the 8 ROM programs, 1 = 8 programs from the 24LC32A. 10k pull-down, to the
              header, and JP1 to strap it high for standalone EEPROM use. The EEPROM's bus is
              on the header too: the Pi can write it while T0 is low (the FV-1 only reads it
              when T0 is high); the FV-1's SCK/SDA have their own pull-ups (3.75k).
  CLIP:       the FV-1's clip output sinks the LED; also on the header (low = clipping).

Power
-----
  +5 V in (the Pi's 5 V or the mixer's) -> AP2112K-3.3 LDO (600 mA; the FV-1 takes 55 mA
  typ, 70 max). AVDD, DVDD, REFP (through 100R, datasheet) on 3.3 V; REFN to ground.
"""
import uuid, csv

GRID    = 1.27
ROOT    = str(uuid.uuid4())
PROJECT = "groovecan_fv1_send"
def uid(): return str(uuid.uuid4())
def ong(v): return round(round(v/GRID)*GRID, 4)

# ---- footprints (KiCad 9 standard libraries) --------------------------------
FP = {
 "R":    "Resistor_SMD:R_1206_3216Metric",
 "C":    "Capacitor_SMD:C_1206_3216Metric",
 "LED":  "LED_SMD:LED_1206_3216Metric",                      # pad 1 = cathode
 "XTAL": "Crystal:Crystal_SMD_3215-2Pin_3.2x1.5mm",          # 32.768 kHz, e.g. ABS07
 "JP":   "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
 "HDR12":"Connector_PinHeader_2.54mm:PinHeader_2x06_P2.54mm_Vertical_SMD",
 "HDR10":"Connector_PinHeader_2.54mm:PinHeader_2x05_P2.54mm_Vertical_SMD",
 "FV1":  "Package_SO:SOIC-28W_7.5x17.9mm_P1.27mm",          # FV-1 / SPN1001, 300 mil
 "DAC":  "Package_SO:MSOP-10_3x3mm_P0.5mm",                 # MCP4728-E/UN
 "EE":   "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",             # 24LC32A-I/SN
 "LDO":  "Package_TO_SOT_SMD:SOT-23-5",                     # AP2112K-3.3TRG1
}

def dip(k):
    """k pads a side: 1 top-left down to k, k+1 bottom-right up to 2k (SO numbering)."""
    ys=[2.54*((k-1)/2.0 - i) for i in range(k)]
    m={}
    for i in range(k): m[str(i+1)]   = (-7.62, round(ys[i],4),   0)
    for i in range(k): m[str(2*k-i)] = ( 7.62, round(ys[i],4), 180)
    return m
def header(n):   # 2 x n/2, odd pads left, even right, 1-2 at the top
    return {str(p):(-7.62 if p%2 else 7.62, round(2.54*((n//2-1)/2.0-(p-1)//2),4),
                    0 if p%2 else 180) for p in range(1,n+1)}
TWO_PIN = {"1":(0, 3.81,270), "2":(0,-3.81, 90)}
SYM = {
 "R": TWO_PIN, "C": TWO_PIN, "LED": TWO_PIN, "XTAL": TWO_PIN, "JP": TWO_PIN,
 "HDR12": header(12), "HDR10": header(10),
 "FV1": dip(14), "DAC": dip(5), "EE": dip(4),
 "LDO": {"1":(-7.62,2.54,0), "2":(-7.62,0,0), "3":(-7.62,-2.54,0), "5":(7.62,2.54,180), "4":(7.62,-2.54,180)},
}

def _pin(num,dx,dy,ang):
    return (f'\t\t\t\t(pin passive line (at {dx} {dy} {ang}) (length 2.54)\n'
            f'\t\t\t\t\t(name "~" (effects (font (size 1.27 1.27))))\n'
            f'\t\t\t\t\t(number "{num}" (effects (font (size 1.27 1.27)))))')
def libsym(name):
    pm=SYM[name]
    half=max(abs(dy) for _,dy,_ in pm.values())+1.27
    halfw=1.27 if pm is TWO_PIN else 5.08
    L=[f'\t\t(symbol "fv:{name}"', '\t\t\t(pin_numbers (hide yes))', '\t\t\t(pin_names (offset 0) (hide yes))',
       '\t\t\t(exclude_from_sim no)\n\t\t\t(in_bom yes)\n\t\t\t(on_board yes)',
       f'\t\t\t(property "Reference" "U" (at 0 {half+1.27} 0) (effects (font (size 1.27 1.27))))',
       f'\t\t\t(property "Value" "{name}" (at 0 {-half-1.27} 0) (effects (font (size 1.27 1.27))))',
       '\t\t\t(property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       '\t\t\t(property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       '\t\t\t(property "Description" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))',
       f'\t\t\t(symbol "{name}_0_1"',
       f'\t\t\t\t(rectangle (start {-halfw} {half}) (end {halfw} {-half}) (stroke (width 0.254) (type default)) (fill (type none))))',
       f'\t\t\t(symbol "{name}_1_1"']
    for num,(dx,dy,ang) in sorted(pm.items(), key=lambda kv:int(kv[0])): L.append(_pin(num,dx,dy,ang))
    L += ['\t\t\t)', '\t\t\t(embedded_fonts no)', '\t\t)']
    return "\n".join(L)

class D:
    def __init__(s): s.inst=[]; s.labels=[]; s.net={}; s.bom={}; s.usedlib=set()
    def place(s,ref,sym,value,x,y,note=""):
        x,y=ong(x),ong(y); fp=FP[sym]; s.usedlib.add(sym)
        s.inst.append((ref,sym,value,fp,x,y,list(SYM[sym].keys()))); s.bom[ref]=(fp,value,note)
        def attach(pin,net):
            dx,dy,_=SYM[sym][pin]; px,py=ong(x+dx),ong(y-dy)
            s.labels.append((net,px,py)); s.net.setdefault(net,[]).append((ref,pin))
        return attach
d=D()
def two(ref,sym,value,x,y,a,b,note=""):
    p=d.place(ref,sym,value,x,y,note); p("1",a); p("2",b)

# ---- the FV-1 ---------------------------------------------------------------
fv=d.place("U1","FV1","FV-1 (SPN1001)",150,120)
for pad,net in {"1":"LIN","2":"RIN","3":"MID","4":"GND","5":"CLIP","6":"+3V3","7":"GND","8":"+3V3",
                "9":"X2","10":"X1","11":"GND","12":"GND","13":"T0","14":"EE_SCL","15":"EE_SDA",
                "16":"S0","17":"S1","18":"S2","19":"GND","20":"POT0","21":"POT1","22":"POT2",
                "23":"+3V3","24":"GND","25":"GND","26":"REFP","27":"ROUT","28":"LOUT"}.items():
    fv(pad,net)   # 12 = T1 (ground for normal operation), 25 = REFN

# ---- inputs: pad, coupling, 1k + 1n C0G at the pins --------------------------
for k,(ch,pin_net) in enumerate((("L","LIN"),("R","RIN"))):
    y=60+k*40
    two(f"Rser{ch}","R","10k",40,y,f"SEND_{ch}",f"PAD_{ch}","0R for a -10 dBV source")
    two(f"Rsh{ch}","R","10k",52,y,f"PAD_{ch}","GND","leave off for a -10 dBV source")
    two(f"Cin{ch}","C","1u",64,y,f"PAD_{ch}",f"CIN_{ch}","X7R 16V")
    two(f"Rin{ch}","R","1k",76,y,f"CIN_{ch}",pin_net)
    two(f"Cf{ch}","C","1n",88,y,pin_net,"GND","C0G/NP0")

# ---- outputs: 3u3, 10k load, 1k + 2n2 -----------------------------------------
for k,(ch,pin_net) in enumerate((("L","LOUT"),("R","ROUT"))):
    y=60+k*40
    two(f"Cout{ch}","C","3u3",210,y,pin_net,f"OUTC_{ch}","X7R 16V")
    two(f"Rld{ch}","R","10k",222,y,f"OUTC_{ch}","GND")
    two(f"Rf{ch}","R","1k",234,y,f"OUTC_{ch}",f"WET_{ch}")
    two(f"Cfo{ch}","C","2n2",246,y,f"WET_{ch}","GND","C0G/NP0")
    # passive mix into a dry line
    two(f"Rmw{ch}","R","10k",262,y,f"WET_{ch}",f"MIX_{ch}","optional: passive mix")
    two(f"Rmd{ch}","R","10k",274,y,f"DRY_{ch}",f"MIX_{ch}","optional: passive mix")

# ---- references, crystal, clip LED ----------------------------------------------
two("Cmid","C","1u",120,190,"MID","GND","X7R")
two("Rrefp","R","100",134,190,"+3V3","REFP")
two("Crefp","C","1u",146,190,"REFP","GND","X7R")
two("Y1","XTAL","32.768kHz",162,190,"X1","X2","ABS07-32.768KHZ-T or similar")
two("Cx2","C","15p",176,190,"X2","GND","C0G; 15-27p to suit the crystal")
two("D1","LED","CLIP",192,190,"LED_K","+3V3","red 1206; pad 1 = cathode")   # 3V3 -> LED -> 100R -> CLIP sinks
two("Rled","R","100",204,190,"LED_K","CLIP")

# ---- program select / ROM-EEPROM select pull-downs, JP1 -------------------------
for k,net in enumerate(("S0","S1","S2","T0")):
    two(f"Rpd{net}","R","10k",40+k*12,190,net,"GND","pull-down")
two("JP1","JP","T0=EEPROM",92,190,"T0","+3V3","bridge for standalone EEPROM programs")

# ---- EEPROM 24LC32A (programs 8-15) -------------------------------------------
ee=d.place("U3","EE","24LC32A",150,250)
for pad,net in {"1":"GND","2":"GND","3":"GND","4":"GND","5":"EE_SDA","6":"EE_SCL","7":"GND","8":"+3V3"}.items():
    ee(pad,net)   # A0-A2 low: address 0x50; WP low: writable
two("CdEE","C","100n",172,250,"+3V3","GND")

# ---- MCP4728 quad DAC: POT0-POT2 (+ spare) ---------------------------------------
dac=d.place("U4","DAC","MCP4728",80,250)
for pad,net in {"1":"+3V3","2":"SDA","3":"SCL","4":"GND","5":"DAC_RDY","6":"POT0","7":"POT1",
                "8":"POT2","9":"DAC_D","10":"GND"}.items():
    dac(pad,net)   # 4 = /LDAC low: each write takes effect at once; 5 = RDY/BSY, unused
two("CdDAC","C","100n",102,250,"+3V3","GND")

# ---- power: 5 V -> 3.3 V LDO, decoupling ---------------------------------------
ldo=d.place("U2","LDO","AP2112K-3.3",230,250)
ldo("1","+5V"); ldo("2","GND"); ldo("3","+5V"); ldo("4","LDO_NC"); ldo("5","+3V3")
two("Cldi","C","10u",252,250,"+5V","GND","X5R 10V")
two("Cldo","C","10u",264,250,"+3V3","GND","X5R 10V")
for k,ref in enumerate(("CdA","CdD1","CdD2")):   # AVDD pin 6, DVDD pins 8 and 23, at the pins
    two(ref,"C","100n",280+k*12,250,"+3V3","GND","at FV-1 pin "+("6","8","23")[k])

# ---- connectors -------------------------------------------------------------------
j1=d.place("J1","HDR12","CONTROL",330,80)
for n,net in ((1,"+5V"),(2,"GND"),(3,"SDA"),(4,"SCL"),(5,"S0"),(6,"S1"),(7,"S2"),(8,"T0"),
              (9,"EE_SDA"),(10,"EE_SCL"),(11,"CLIP"),(12,"DAC_D")):
    j1(str(n),net)
j2=d.place("J2","HDR10","AUDIO",330,140)
for n,net in ((1,"SEND_L"),(2,"SEND_R"),(3,"GND"),(4,"GND"),(5,"WET_L"),(6,"WET_R"),
              (7,"DRY_L"),(8,"DRY_R"),(9,"MIX_L"),(10,"MIX_R")):
    j2(str(n),net)

# ---- emit ---------------------------------------------------------------------------
def prop(name,val,x,y,hide=False):
    h=" (hide yes)" if hide else ""
    return f'\t\t(property "{name}" "{val}" (at {x} {y} 0) (effects (font (size 1.27 1.27)){h}))'
def emit():
    L=['(kicad_sch','\t(version 20250114)','\t(generator "eeschema")','\t(generator_version "9.0")',
       f'\t(uuid "{ROOT}")','\t(paper "A3")','\t(lib_symbols']
    for n in sorted(d.usedlib): L.append(libsym(n))
    L.append('\t)')
    for ref,sym,value,fp,x,y,pins in d.inst:
        two_pin = SYM[sym] is TWO_PIN
        L += ['\t(symbol', f'\t\t(lib_id "fv:{sym}")',
              f'\t\t(at {x} {y} 0)\n\t\t(unit 1)\n\t\t(exclude_from_sim no)\n\t\t(in_bom yes)\n\t\t(on_board yes)\n\t\t(dnp no)',
              f'\t\t(uuid "{uid()}")',
              prop("Reference",ref,x+(2.54 if two_pin else 0),y-(1.27 if two_pin else 8.89+abs(min(dy for _,dy,_ in SYM[sym].values())))),
              prop("Value",value,x+(2.54 if two_pin else 0),y+(1.27 if two_pin else 8.89+abs(min(dy for _,dy,_ in SYM[sym].values())))),
              prop("Footprint",fp,x,y,hide=True), prop("Datasheet","",x,y,hide=True), prop("Description","",x,y,hide=True)]
        for p in pins: L.append(f'\t\t(pin "{p}" (uuid "{uid()}"))')
        L += [f'\t\t(instances (project "{PROJECT}" (path "/{ROOT}" (reference "{ref}") (unit 1))))', '\t)']
    for net,x,y in d.labels:
        L.append(f'\t(label "{net}" (at {x} {y} 0) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid "{uid()}"))')
    L += ['\t(sheet_instances\n\t\t(path "/"\n\t\t\t(page "1")\n\t\t)\n\t)', '\t(embedded_fonts no)', ')']
    return "\n".join(L)

# two pins on one point would be joined whatever their labels say
pts={}
for ref,sym,value,fp,x,y,pins in d.inst:
    for pad,(dx,dy,_) in SYM[sym].items():
        pts.setdefault((ong(x+dx),ong(y-dy)),[]).append(f"{ref}.{pad}")
clash={k:v for k,v in pts.items() if len(v)>1}
for (x,y),v in sorted(clash.items()): print(f"PIN COLLISION at ({x},{y}): {' '.join(v)}")
assert not clash, f"{len(clash)} pin collisions"
# every net but the deliberate singles has two ends or more
singles={"DAC_RDY","LDO_NC"}
lonely=[n for n,ends in d.net.items() if len(ends)<2 and n not in singles]
assert not lonely, f"nets with one end: {lonely}"

open(f"{PROJECT}.kicad_sch","w",newline="\n").write(emit())
with open(f"{PROJECT}_netlist.txt","w",newline="\n") as f:
    f.write(f"groovecan FV-1 effects send\n{len(d.net)} nets, {len(d.bom)} parts, {len(d.labels)} labels\n\n")
    for net in sorted(d.net): f.write(f"{net:10s}: "+", ".join(f'{r}.{p}' for r,p in d.net[net])+"\n")
with open(f"{PROJECT}_bom.csv","w",newline="") as f:
    w=csv.writer(f); w.writerow(["Ref","Value","Footprint","Note"])
    for ref in sorted(d.bom): w.writerow([ref,d.bom[ref][1],d.bom[ref][0],d.bom[ref][2]])
open(f"{PROJECT}.kicad_pro","w",newline="\n").write(
 '{\n  "board": {},\n  "boards": [],\n  "cvpcb": {"equivalence_files": []},\n'
 '  "libraries": {"pinned_footprint_libs": [], "pinned_symbol_libs": []},\n'
 '  "meta": {"filename": "'+PROJECT+'.kicad_pro", "version": 1},\n'
 '  "net_settings": {},\n  "pcbnew": {},\n  "schematic": {},\n  "sheets": [], "text_variables": {}\n}\n')
print(f"parts={len(d.bom)}  nets={len(d.net)}  labels={len(d.labels)}")
