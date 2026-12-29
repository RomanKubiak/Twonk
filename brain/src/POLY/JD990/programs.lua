-- The factory programs, for the list: 64 INTERNAL, 64 PRESET A, 64 PRESET B; and of each one's
-- sounding tones how many use waves the JD-800 has not, and how many there are, so that the list can tell
-- which need the JD-990's own wave ROMs.
local programNames = {
  "Deep SEAmphony", "Fourdimensional", "Ac.Piano 1", "Nasty Man Bass", "DistSynChorus", "Hybrid Strings", "Slow Sync Lead", "Fantasia 990",
  "Vectoring 1", "Genesises", "Digital Rhodes", "Analog Brass 1", "Throaty Clav", "Belstring", "Delicate Lead", "Hearts of Space",
  "Swimotion", "Phlangy Vox Pad", "Midi Stack", "Mr.990 Brass!", "FX Strat <add C>", "Beauty Stack", "Voice Pipe Solo", "Clear Bells",
  "TechnoLFO", "Dawn Sweep", "Pizza Hutt", "Orch Stab 990", "Funky Chicken", "Look into Abyss", "Lyric Pipe Solo", "Psycho <::>",
  "Vectoring 2", "Golden Sands", "MIDIed Grand", "Tenor Break", "Ming Dynasty", "JD's Sentiment", "World -<:>- Lead", "Deduk", "Flourish",
  "Vectoring 3", "Crystal Rhodes 1", "Mo Funk Bass", "Wailing Guitar", "Ghosts", "Digirez Lead", "Radio", "Lover Dance", "Thor!!!",
  "Space Harp", "SyncStringsBass", "Gamelan 990", "Velo Syn Strings", "Fusionic", "CrazyHorse", "Ring Boom", "The RiverII.:.:.",
  "Piano & Voice", "Big Apple Bass", "Book Mark", "Bell-Ringer 990", "Analog 5th Lead", "Mellowtron Str", "Killer Pad", "Pulse Pad",
  "Lovely Vox Pad", "Tempest", "Deep Breath Pad", "Pure Glass", "Cherish", "GlassVoices", "Ac.Piano 2", "Ac.Piano Hybrid",
  "Crystal Rhodes 2", "E.Piano 1", "E.Piano 2", "Agogo Rhodes", "Seq E.Piano", "Whispery Piano", "Pipe Organ", "Choir Organ",
  "CLS 222 <Mod> 1", "Ring Organ", "CLS 222 <Mod> 2", "Jazz Organ", "Dist.Organ", "French New Organ", "Authentic Harp", "Harmo Harpo",
  "Authentic Clav", "Digital Clav", "Nylon Guitar", "6 String Guitar", "Electric Guitar", "Velo Harmonics", "12 String Guitar",
  "Clang Guitar", "Stratomaster PJ", "That's Funky", "ChinaGuitar", "Reso Strat", "Big Country", "Velo-Crunch", "Fretless Bass",
  "Woody Bass", "Velo-Switch Bass", "Slap Bass", "Pick Bass", "Fingered Bass", "Flubber Bass", "House Bass", "Rubber Bass",
  "Big Stick Bass", "Wiry Sync Bass", "A Funk Bass 1", "A Funk Bass 2", "Techno Bass", "Structure Bass", "Mega Mono Bass", "Warm Vibe",
  "Marimba", "Night Kalimba", "Perc Stab", "Harlequin 990", "Cow Vibes", "Ethnic", "AfricaMetals", "JD-T.Chimes", "Wave Bells",
  "Tria Bells", "Lite Delay", "Like Dee", "Reincarnate", "Fantasy Bell", "Ring Chimes", "Brass Section", "Brass Mix", "French Horn",
  "Bad Wolf Horn", "Wagner Chorale", "Analog Brass 2", "Brass Vel.Fall", "Sax Tpt Tbn", "Trumpet Solo", "Harmon Mute", "Trombone Solo",
  "Alto Sax", "Tenor Sax", "Intimate Flute", "Mellowtron Flute", "Panhandler", "Fusion Solo", "Tap Sequence", "Wavy Flutone",
  "KoreanTongPoo", "Lyric Flute Solo", "BendSaxVoice", "Saw Lead", "Bubbly Lead", "990 Strings", "Pizzicato", "Soaring Strings",
  "Silky Strings", "Carry on it", "B/V's Oooze", "Dreaming Time", "Waveola Vox Rize", "Tangerine", "Twinkling String", "Strat'O'Dreams",
  "Euro E.Piano", "Betazoid Harp", "Glory", "Orgatoron", "Oasis", "WinterVox", "From Far East", "Macho Swell", "R-Mod Brass Pad",
  "The Pad", "Story Pad", "Hybrid Poly Syn", "JX Sweepee", "Let's Dance !!", "GreatExpectation", "Letting Go", "Aqueous Strings",
  "CyberneticEmpire", "Kalahari", "Passing Asteroid", "Pink Bomb",
}
local programWaves = {
  {1, 4}, {2, 4}, {1, 2}, {0, 4}, {3, 4}, {1, 4}, {3, 4}, {1, 4}, {4, 4}, {0, 4}, {3, 3}, {0, 3}, {0, 3}, {1, 4}, {0, 4}, {0, 3}, {0, 4},
  {3, 3}, {0, 3}, {1, 4}, {2, 2}, {0, 3}, {2, 3}, {0, 3}, {0, 3}, {2, 2}, {1, 4}, {4, 4}, {3, 3}, {1, 4}, {2, 2}, {1, 4}, {0, 4}, {1, 4},
  {0, 2}, {3, 4}, {0, 3}, {0, 4}, {1, 2}, {0, 1}, {4, 4}, {4, 4}, {0, 3}, {0, 3}, {0, 3}, {2, 4}, {0, 4}, {1, 4}, {3, 4}, {0, 4}, {2, 3},
  {0, 3}, {0, 3}, {2, 4}, {0, 4}, {1, 3}, {0, 4}, {1, 4}, {3, 3}, {3, 3}, {0, 3}, {0, 3}, {0, 3}, {3, 4}, {0, 4}, {0, 3}, {3, 3}, {0, 4},
  {0, 4}, {2, 4}, {0, 2}, {2, 3}, {3, 3}, {3, 3}, {2, 4}, {2, 2}, {2, 2}, {0, 4}, {0, 4}, {0, 4}, {4, 4}, {0, 4}, {4, 4}, {2, 4}, {0, 4},
  {2, 4}, {2, 4}, {0, 3}, {1, 1}, {1, 2}, {2, 2}, {2, 3}, {1, 1}, {1, 1}, {1, 1}, {3, 3}, {2, 2}, {3, 3}, {1, 3}, {0, 3}, {1, 3}, {2, 4},
  {2, 2}, {0, 3}, {1, 1}, {1, 1}, {2, 2}, {1, 1}, {1, 1}, {2, 2}, {0, 2}, {1, 3}, {1, 3}, {0, 4}, {1, 2}, {0, 3}, {0, 2}, {2, 4}, {2, 3},
  {0, 3}, {1, 2}, {0, 1}, {0, 3}, {0, 4}, {0, 3}, {1, 4}, {0, 3}, {0, 4}, {0, 4}, {0, 3}, {0, 4}, {4, 4}, {3, 4}, {2, 3}, {1, 4}, {0, 2},
  {2, 2}, {3, 3}, {0, 1}, {0, 2}, {2, 3}, {0, 2}, {4, 4}, {4, 4}, {1, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {1, 2}, {2, 4}, {0, 2}, {0, 4},
  {0, 3}, {0, 2}, {0, 2}, {2, 2}, {3, 3}, {0, 2}, {2, 3}, {1, 3}, {0, 1}, {1, 1}, {1, 3}, {2, 4}, {2, 2}, {2, 3}, {0, 3}, {3, 4}, {0, 4},
  {0, 3}, {3, 4}, {0, 3}, {1, 4}, {0, 4}, {2, 4}, {0, 3}, {0, 4}, {0, 4}, {0, 2}, {0, 4}, {0, 3}, {0, 4}, {0, 2}, {3, 4}, {1, 4}, {2, 2},
  {0, 4}, {1, 4}, {1, 4}, {0, 4}, {0, 1},
}
-- the 195 waves, and the orders the effects of each group can stand in
local waveNames = {
  "Syn Saw 1", "Syn Saw 2", "FAT Saw", "FAT Square", "Syn Pulse1", "Syn Pulse2", "Syn Pulse3", "Syn Pulse4", "Syn Pulse5", "Pulse Mod",
  "Triangle", "Syn Sine", "Soft Pad", "Wire Str", "MIDI Clav", "Spark Vox1", "Spark Vox2", "Syn Sax", "Clav Wave", "Cello Wave",
  "BrightDigi", "Cutters", "Syn Bass", "Rad Hose", "Vocal Wave", "Wally Wave", "Brusky lp", "Digiwave", "Can Wave 1", "Can Wave 2",
  "EML 5th", "Wave Scan", "Nasty", "Wave Table", "Fine Wine", "Funk Bass1", "Funk Bass2", "Strat Sust", "Harp Harm", "Full Organ",
  "Full Draw", "Doo", "ZZZ Vox", "Org Vox", "Male Vox", "Kalimba", "Xylo", "Marim Wave", "Log Drum", "AgogoBells", "Bottle Hit",
  "Gamelan 1", "Gamelan 2", "Gamelan 3", "Tabla", "Pole lp", "Pluck Harp", "Nylon Str", "Hooky", "Muters", "Klack Wave", "Crystal",
  "Digi Bell", "FingerBell", "Digi Chime", "Bell Wave", "Org Bell", "Scrape Gut", "Start Atk", "Hellow Bs", "Piano Atk", "EP Hard",
  "Clear Keys", "EP Distone", "Flute Push", "Shami", "Wood Crak", "Klmba Atk", "Block", "Org Atk 1", "Org Atk 2", "Cowbell", "Sm Metal",
  "StrikePole", "Pizz", "Switch", "Tuba Slap", "Plink", "Plunk", "EP Atk", "TVF_Trig", "Flute Tone", "Pan Pipe", "BottleBlow", "Shaku Atk",
  "FlugelWave", "French", "WhiteNoise", "Pink Noise", "Pitch Wind", "Vox Noise1", "Vox Noise2", "CrunchWind", "ThroatWind", "Metal Wind",
  "Windago", "Anklungs", "Wind Chime", "Ac Piano 1", "SA Rhodes 1", "SA Rhodes 2", "E.Piano 1", "E.Piano 2", "Clav 1", "Organ 1",
  "Jazz Organ", "Pipe Organ", "Nylton GTR", "6STR GTR", "GTR HARM", "Mute GTR 1", "Pop Strat", "Stratus", "SYN GTR", "Harp 1", "Pick Bass",
  "E.Bass", "Fretless 1", "Upright BS", "Slap Bass 1", "Slap & Pop", "Slap Bass 2", "Slap Bass 3", "Flute 1", "Trumpet 1", "Trombone 1",
  "Harmon Mute1", "Alto Sax 1", "Tenor Sax 1", "Blow Pipe", "Trumpet SECT", "Strings", "SYN VOX 1", "SYN VOX 2", "Org Vox 2", "Pop Voice",
  "Fantasynth", "Fanta Bell", "Vibes", "Steel Drums", "MMM Vox", "Lead Wave", "Feedbackwave", "Rattles", "Tin Wave", "Spectrum 1",
  "Solid Kick", "Room Kick", "808 K Long", "Hard SN", "808 SN", "90's SN", "Bigshot SN", "Power SN", "Power Tom", "Closed HH1",
  "Closed HH2", "Open HH", "Crash Cym", "Ride Cym", "808 Claps", "Maraca", "Cabasa Up", "CabasaDown", "Slpa Cga", "Mute Cga 1",
  "Mute Cga 2", "Hi Conga", "Lo Conga", "Snaps", "Tambourine", "Cowbell 2", "Saw +DC", "Sqr +DC", "Pulse1 +DC", "Pulse2 +DC", "Pulse3 +DC",
  "Pulse4 +DC", "Pulse5 +DC", "Triangle +DC", "Sine +DC", "Loop 1", "Loop 2", "Loop 3", "Loop 4",
}
local ordersA = {
  "DPSE", "DPES", "DSEP", "DSPE", "DEPS", "DESP", "PDSE", "PDES", "PSED", "PSDE", "PEDS", "PESD", "SPDE", "SPED", "SDEP", "SDPE", "SEPD",
  "SEDP", "EPSD", "EPDS", "ESDP", "ESPD", "EDPS", "EDSP",
}
local ordersB = {
  "CDR", "CRD", "DCR", "DRC", "RCD", "RDC",
}
