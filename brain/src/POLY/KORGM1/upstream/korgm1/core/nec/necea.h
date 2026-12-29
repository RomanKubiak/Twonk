// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
// Ported from MAME (src/devices/cpu/nec) by tools/port_nec.py; MAME's licence and copyright
// notice are kept above. Changes: nec_common_device renamed nec_cpu.

uint32_t nec_cpu::EA_000() { m_EO=Wreg(BW)+Wreg(IX); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_001() { m_EO=Wreg(BW)+Wreg(IY); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_002() { m_EO=Wreg(BP)+Wreg(IX); m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_003() { m_EO=Wreg(BP)+Wreg(IY); m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_004() { m_EO=Wreg(IX); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_005() { m_EO=Wreg(IY); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_006() { m_EO=fetch(); m_EO+=fetch()<<8; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_007() { m_EO=Wreg(BW); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }

uint32_t nec_cpu::EA_100() { m_EO=(Wreg(BW)+Wreg(IX)+(int8_t)fetch()); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_101() { m_EO=(Wreg(BW)+Wreg(IY)+(int8_t)fetch()); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_102() { m_EO=(Wreg(BP)+Wreg(IX)+(int8_t)fetch()); m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_103() { m_EO=(Wreg(BP)+Wreg(IY)+(int8_t)fetch()); m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_104() { m_EO=(Wreg(IX)+(int8_t)fetch()); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_105() { m_EO=(Wreg(IY)+(int8_t)fetch()); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_106() { m_EO=(Wreg(BP)+(int8_t)fetch()); m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_107() { m_EO=(Wreg(BW)+(int8_t)fetch()); m_EA=DefaultBase(DS0)+m_EO; return m_EA; }

uint32_t nec_cpu::EA_200() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BW)+Wreg(IX)+(int16_t)m_E16; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_201() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BW)+Wreg(IY)+(int16_t)m_E16; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_202() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BP)+Wreg(IX)+(int16_t)m_E16; m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_203() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BP)+Wreg(IY)+(int16_t)m_E16; m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_204() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(IX)+(int16_t)m_E16; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_205() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(IY)+(int16_t)m_E16; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_206() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BP)+(int16_t)m_E16; m_EA=DefaultBase(SS)+m_EO; return m_EA; }
uint32_t nec_cpu::EA_207() { m_E16=fetch(); m_E16+=fetch()<<8; m_EO=Wreg(BW)+(int16_t)m_E16; m_EA=DefaultBase(DS0)+m_EO; return m_EA; }

const nec_cpu::nec_eahandler nec_cpu::s_GetEA[192]=
{
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,
	&nec_cpu::EA_000, &nec_cpu::EA_001, &nec_cpu::EA_002, &nec_cpu::EA_003, &nec_cpu::EA_004, &nec_cpu::EA_005, &nec_cpu::EA_006, &nec_cpu::EA_007,

	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,
	&nec_cpu::EA_100, &nec_cpu::EA_101, &nec_cpu::EA_102, &nec_cpu::EA_103, &nec_cpu::EA_104, &nec_cpu::EA_105, &nec_cpu::EA_106, &nec_cpu::EA_107,

	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207,
	&nec_cpu::EA_200, &nec_cpu::EA_201, &nec_cpu::EA_202, &nec_cpu::EA_203, &nec_cpu::EA_204, &nec_cpu::EA_205, &nec_cpu::EA_206, &nec_cpu::EA_207
};
