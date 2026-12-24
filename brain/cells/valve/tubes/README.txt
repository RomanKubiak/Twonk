PARTS FOR THE VALVE SYNTH

Every *.tube file here is a tube, or another part, that you can put into a socket of the synth, by its name. Copy a new one in, or change
one, and it is there within some seconds, while the synth plays. Delete a file that came with the synth and it is
written again as it was when the synth next starts.

Easiest: copy one of the same kind, give it another file name and another "name", and change the numbers.

A line is a word and its value; # begins a remark. Volts, amps, watts, seconds.

  name          what it is called (16 letters)
  kind          triode, pentode, beam, gas, opamp, diode, multiplier or transformer

A triode is Koren's, as most SPICE models of tubes are: mu ex kg1 kp kvb. A line of theirs can be pasted in whole:
  + PARAMS: MU=100 EX=1.4 KG1=1060 KP=600 KVB=300 RGI=2000
(kg instead of kg1 is half of it.)
A pentode: mu ex kg kp kvb share      share: how much of the current its screen takes; kvb: its plate's knee, volts
A beam tube: mu xs w ka plate kvb     as 6BN6.tube
A gas tube: drop deionise jitter      as 2D21.tube; only for the oscillators
An op-amp: bandwidth slew high low crossover     as TL072.tube; for the mixer, the output, the ring amp
The ring modulator takes tubes, and these, each with its own circuit:
  A diode, four in a ring: is n rs    SPICE's numbers, as 1N4148.tube
  A multiplier chip: signal carrier   the volts at which each input bends; leak.signal leak.carrier: what gets past
  A transformer before and after it (RING IRON): low high (hertz) full (the volts at 50 Hz that fill its core)

What it bears, and how the circuit is made for it when TUBES > PARTS is MATCHED:
  max.volts max.watts   its plate's limits, for each half of a twin
  current               the most a stage makes it pass
  supply                the supply it is given (else 150 V, or 3/4 of max.volts)
  screen                its screen's volts (else half the supply)
  emission              the most its cathode can give when hot (else 30 times current); POWER > HEATERS takes it away
  heater.volts heater.amps
  sections              2 for a twin
  direct 1              its heater is its cathode
