// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
// Ported from MAME (src/devices/cpu/nec) by tools/port_nec.py; MAME's licence and copyright
// notice are kept above. Changes: nec_common_device renamed nec_cpu.

const nec_cpu::nec_ophandler nec_cpu::s_nec_instruction[256] =
{
	&nec_cpu::i_add_br8,      /* 0x00 */
	&nec_cpu::i_add_wr16,     /* 0x01 */
	&nec_cpu::i_add_r8b,      /* 0x02 */
	&nec_cpu::i_add_r16w,     /* 0x03 */
	&nec_cpu::i_add_ald8,     /* 0x04 */
	&nec_cpu::i_add_axd16,    /* 0x05 */
	&nec_cpu::i_push_es,      /* 0x06 */
	&nec_cpu::i_pop_es,       /* 0x07 */
	&nec_cpu::i_or_br8,       /* 0x08 */
	&nec_cpu::i_or_wr16,      /* 0x09 */
	&nec_cpu::i_or_r8b,       /* 0x0a */
	&nec_cpu::i_or_r16w,      /* 0x0b */
	&nec_cpu::i_or_ald8,      /* 0x0c */
	&nec_cpu::i_or_axd16,     /* 0x0d */
	&nec_cpu::i_push_cs,      /* 0x0e */
	&nec_cpu::i_pre_nec,      /* 0x0f */
	&nec_cpu::i_adc_br8,      /* 0x10 */
	&nec_cpu::i_adc_wr16,     /* 0x11 */
	&nec_cpu::i_adc_r8b,      /* 0x12 */
	&nec_cpu::i_adc_r16w,     /* 0x13 */
	&nec_cpu::i_adc_ald8,     /* 0x14 */
	&nec_cpu::i_adc_axd16,    /* 0x15 */
	&nec_cpu::i_push_ss,      /* 0x16 */
	&nec_cpu::i_pop_ss,       /* 0x17 */
	&nec_cpu::i_sbb_br8,      /* 0x18 */
	&nec_cpu::i_sbb_wr16,     /* 0x19 */
	&nec_cpu::i_sbb_r8b,      /* 0x1a */
	&nec_cpu::i_sbb_r16w,     /* 0x1b */
	&nec_cpu::i_sbb_ald8,     /* 0x1c */
	&nec_cpu::i_sbb_axd16,    /* 0x1d */
	&nec_cpu::i_push_ds,      /* 0x1e */
	&nec_cpu::i_pop_ds,       /* 0x1f */
	&nec_cpu::i_and_br8,      /* 0x20 */
	&nec_cpu::i_and_wr16,     /* 0x21 */
	&nec_cpu::i_and_r8b,      /* 0x22 */
	&nec_cpu::i_and_r16w,     /* 0x23 */
	&nec_cpu::i_and_ald8,     /* 0x24 */
	&nec_cpu::i_and_axd16,    /* 0x25 */
	&nec_cpu::i_es,           /* 0x26 */
	&nec_cpu::i_daa,          /* 0x27 */
	&nec_cpu::i_sub_br8,      /* 0x28 */
	&nec_cpu::i_sub_wr16,     /* 0x29 */
	&nec_cpu::i_sub_r8b,      /* 0x2a */
	&nec_cpu::i_sub_r16w,     /* 0x2b */
	&nec_cpu::i_sub_ald8,     /* 0x2c */
	&nec_cpu::i_sub_axd16,    /* 0x2d */
	&nec_cpu::i_cs,           /* 0x2e */
	&nec_cpu::i_das,          /* 0x2f */
	&nec_cpu::i_xor_br8,      /* 0x30 */
	&nec_cpu::i_xor_wr16,     /* 0x31 */
	&nec_cpu::i_xor_r8b,      /* 0x32 */
	&nec_cpu::i_xor_r16w,     /* 0x33 */
	&nec_cpu::i_xor_ald8,     /* 0x34 */
	&nec_cpu::i_xor_axd16,    /* 0x35 */
	&nec_cpu::i_ss,           /* 0x36 */
	&nec_cpu::i_aaa,          /* 0x37 */
	&nec_cpu::i_cmp_br8,      /* 0x38 */
	&nec_cpu::i_cmp_wr16,     /* 0x39 */
	&nec_cpu::i_cmp_r8b,      /* 0x3a */
	&nec_cpu::i_cmp_r16w,     /* 0x3b */
	&nec_cpu::i_cmp_ald8,     /* 0x3c */
	&nec_cpu::i_cmp_axd16,    /* 0x3d */
	&nec_cpu::i_ds,           /* 0x3e */
	&nec_cpu::i_aas,          /* 0x3f */
	&nec_cpu::i_inc_ax,       /* 0x40 */
	&nec_cpu::i_inc_cx,       /* 0x41 */
	&nec_cpu::i_inc_dx,       /* 0x42 */
	&nec_cpu::i_inc_bx,       /* 0x43 */
	&nec_cpu::i_inc_sp,       /* 0x44 */
	&nec_cpu::i_inc_bp,       /* 0x45 */
	&nec_cpu::i_inc_si,       /* 0x46 */
	&nec_cpu::i_inc_di,       /* 0x47 */
	&nec_cpu::i_dec_ax,       /* 0x48 */
	&nec_cpu::i_dec_cx,       /* 0x49 */
	&nec_cpu::i_dec_dx,       /* 0x4a */
	&nec_cpu::i_dec_bx,       /* 0x4b */
	&nec_cpu::i_dec_sp,       /* 0x4c */
	&nec_cpu::i_dec_bp,       /* 0x4d */
	&nec_cpu::i_dec_si,       /* 0x4e */
	&nec_cpu::i_dec_di,       /* 0x4f */
	&nec_cpu::i_push_ax,      /* 0x50 */
	&nec_cpu::i_push_cx,      /* 0x51 */
	&nec_cpu::i_push_dx,      /* 0x52 */
	&nec_cpu::i_push_bx,      /* 0x53 */
	&nec_cpu::i_push_sp,      /* 0x54 */
	&nec_cpu::i_push_bp,      /* 0x55 */
	&nec_cpu::i_push_si,      /* 0x56 */
	&nec_cpu::i_push_di,      /* 0x57 */
	&nec_cpu::i_pop_ax,       /* 0x58 */
	&nec_cpu::i_pop_cx,       /* 0x59 */
	&nec_cpu::i_pop_dx,       /* 0x5a */
	&nec_cpu::i_pop_bx,       /* 0x5b */
	&nec_cpu::i_pop_sp,       /* 0x5c */
	&nec_cpu::i_pop_bp,       /* 0x5d */
	&nec_cpu::i_pop_si,       /* 0x5e */
	&nec_cpu::i_pop_di,       /* 0x5f */
	&nec_cpu::i_pusha,        /* 0x60 */
	&nec_cpu::i_popa,         /* 0x61 */
	&nec_cpu::i_chkind,       /* 0x62 */
	&nec_cpu::i_invalid,      /* 0x63 */
	&nec_cpu::i_repnc,        /* 0x64 */
	&nec_cpu::i_repc,         /* 0x65 */
	&nec_cpu::i_invalid,      /* 0x66 */
	&nec_cpu::i_invalid,      /* 0x67 */
	&nec_cpu::i_push_d16,     /* 0x68 */
	&nec_cpu::i_imul_d16,     /* 0x69 */
	&nec_cpu::i_push_d8,      /* 0x6a */
	&nec_cpu::i_imul_d8,      /* 0x6b */
	&nec_cpu::i_insb,         /* 0x6c */
	&nec_cpu::i_insw,         /* 0x6d */
	&nec_cpu::i_outsb,        /* 0x6e */
	&nec_cpu::i_outsw,        /* 0x6f */
	&nec_cpu::i_jo,           /* 0x70 */
	&nec_cpu::i_jno,          /* 0x71 */
	&nec_cpu::i_jc,           /* 0x72 */
	&nec_cpu::i_jnc,          /* 0x73 */
	&nec_cpu::i_jz,           /* 0x74 */
	&nec_cpu::i_jnz,          /* 0x75 */
	&nec_cpu::i_jce,          /* 0x76 */
	&nec_cpu::i_jnce,         /* 0x77 */
	&nec_cpu::i_js,           /* 0x78 */
	&nec_cpu::i_jns,          /* 0x79 */
	&nec_cpu::i_jp,           /* 0x7a */
	&nec_cpu::i_jnp,          /* 0x7b */
	&nec_cpu::i_jl,           /* 0x7c */
	&nec_cpu::i_jnl,          /* 0x7d */
	&nec_cpu::i_jle,          /* 0x7e */
	&nec_cpu::i_jnle,         /* 0x7f */
	&nec_cpu::i_80pre,        /* 0x80 */
	&nec_cpu::i_81pre,        /* 0x81 */
	&nec_cpu::i_82pre,        /* 0x82 */
	&nec_cpu::i_83pre,        /* 0x83 */
	&nec_cpu::i_test_br8,     /* 0x84 */
	&nec_cpu::i_test_wr16,    /* 0x85 */
	&nec_cpu::i_xchg_br8,     /* 0x86 */
	&nec_cpu::i_xchg_wr16,    /* 0x87 */
	&nec_cpu::i_mov_br8,      /* 0x88 */
	&nec_cpu::i_mov_wr16,     /* 0x89 */
	&nec_cpu::i_mov_r8b,      /* 0x8a */
	&nec_cpu::i_mov_r16w,     /* 0x8b */
	&nec_cpu::i_mov_wsreg,    /* 0x8c */
	&nec_cpu::i_lea,          /* 0x8d */
	&nec_cpu::i_mov_sregw,    /* 0x8e */
	&nec_cpu::i_popw,         /* 0x8f */
	&nec_cpu::i_nop,          /* 0x90 */
	&nec_cpu::i_xchg_axcx,    /* 0x91 */
	&nec_cpu::i_xchg_axdx,    /* 0x92 */
	&nec_cpu::i_xchg_axbx,    /* 0x93 */
	&nec_cpu::i_xchg_axsp,    /* 0x94 */
	&nec_cpu::i_xchg_axbp,    /* 0x95 */
	&nec_cpu::i_xchg_axsi,    /* 0x96 */
	&nec_cpu::i_xchg_axdi,    /* 0x97 */
	&nec_cpu::i_cbw,          /* 0x98 */
	&nec_cpu::i_cwd,          /* 0x99 */
	&nec_cpu::i_call_far,     /* 0x9a */
	&nec_cpu::i_wait,         /* 0x9b */
	&nec_cpu::i_pushf,        /* 0x9c */
	&nec_cpu::i_popf,         /* 0x9d */
	&nec_cpu::i_sahf,         /* 0x9e */
	&nec_cpu::i_lahf,         /* 0x9f */
	&nec_cpu::i_mov_aldisp,   /* 0xa0 */
	&nec_cpu::i_mov_axdisp,   /* 0xa1 */
	&nec_cpu::i_mov_dispal,   /* 0xa2 */
	&nec_cpu::i_mov_dispax,   /* 0xa3 */
	&nec_cpu::i_movsb,        /* 0xa4 */
	&nec_cpu::i_movsw,        /* 0xa5 */
	&nec_cpu::i_cmpsb,        /* 0xa6 */
	&nec_cpu::i_cmpsw,        /* 0xa7 */
	&nec_cpu::i_test_ald8,    /* 0xa8 */
	&nec_cpu::i_test_axd16,   /* 0xa9 */
	&nec_cpu::i_stosb,        /* 0xaa */
	&nec_cpu::i_stosw,        /* 0xab */
	&nec_cpu::i_lodsb,        /* 0xac */
	&nec_cpu::i_lodsw,        /* 0xad */
	&nec_cpu::i_scasb,        /* 0xae */
	&nec_cpu::i_scasw,        /* 0xaf */
	&nec_cpu::i_mov_ald8,     /* 0xb0 */
	&nec_cpu::i_mov_cld8,     /* 0xb1 */
	&nec_cpu::i_mov_dld8,     /* 0xb2 */
	&nec_cpu::i_mov_bld8,     /* 0xb3 */
	&nec_cpu::i_mov_ahd8,     /* 0xb4 */
	&nec_cpu::i_mov_chd8,     /* 0xb5 */
	&nec_cpu::i_mov_dhd8,     /* 0xb6 */
	&nec_cpu::i_mov_bhd8,     /* 0xb7 */
	&nec_cpu::i_mov_axd16,    /* 0xb8 */
	&nec_cpu::i_mov_cxd16,    /* 0xb9 */
	&nec_cpu::i_mov_dxd16,    /* 0xba */
	&nec_cpu::i_mov_bxd16,    /* 0xbb */
	&nec_cpu::i_mov_spd16,    /* 0xbc */
	&nec_cpu::i_mov_bpd16,    /* 0xbd */
	&nec_cpu::i_mov_sid16,    /* 0xbe */
	&nec_cpu::i_mov_did16,    /* 0xbf */
	&nec_cpu::i_rotshft_bd8,  /* 0xc0 */
	&nec_cpu::i_rotshft_wd8,  /* 0xc1 */
	&nec_cpu::i_ret_d16,      /* 0xc2 */
	&nec_cpu::i_ret,          /* 0xc3 */
	&nec_cpu::i_les_dw,       /* 0xc4 */
	&nec_cpu::i_lds_dw,       /* 0xc5 */
	&nec_cpu::i_mov_bd8,      /* 0xc6 */
	&nec_cpu::i_mov_wd16,     /* 0xc7 */
	&nec_cpu::i_enter,        /* 0xc8 */
	&nec_cpu::i_leave,        /* 0xc9 */
	&nec_cpu::i_retf_d16,     /* 0xca */
	&nec_cpu::i_retf,         /* 0xcb */
	&nec_cpu::i_int3,         /* 0xcc */
	&nec_cpu::i_int,          /* 0xcd */
	&nec_cpu::i_into,         /* 0xce */
	&nec_cpu::i_iret,         /* 0xcf */
	&nec_cpu::i_rotshft_b,    /* 0xd0 */
	&nec_cpu::i_rotshft_w,    /* 0xd1 */
	&nec_cpu::i_rotshft_bcl,  /* 0xd2 */
	&nec_cpu::i_rotshft_wcl,  /* 0xd3 */
	&nec_cpu::i_aam,          /* 0xd4 */
	&nec_cpu::i_aad,          /* 0xd5 */
	&nec_cpu::i_setalc,       /* 0xd6 */
	&nec_cpu::i_trans,        /* 0xd7 */
	&nec_cpu::i_fpo,          /* 0xd8 */
	&nec_cpu::i_fpo,          /* 0xd9 */
	&nec_cpu::i_fpo,          /* 0xda */
	&nec_cpu::i_fpo,          /* 0xdb */
	&nec_cpu::i_fpo,          /* 0xdc */
	&nec_cpu::i_fpo,          /* 0xdd */
	&nec_cpu::i_fpo,          /* 0xde */
	&nec_cpu::i_fpo,          /* 0xdf */
	&nec_cpu::i_loopne,       /* 0xe0 */
	&nec_cpu::i_loope,        /* 0xe1 */
	&nec_cpu::i_loop,         /* 0xe2 */
	&nec_cpu::i_jcxz,         /* 0xe3 */
	&nec_cpu::i_inal,         /* 0xe4 */
	&nec_cpu::i_inax,         /* 0xe5 */
	&nec_cpu::i_outal,        /* 0xe6 */
	&nec_cpu::i_outax,        /* 0xe7 */
	&nec_cpu::i_call_d16,     /* 0xe8 */
	&nec_cpu::i_jmp_d16,      /* 0xe9 */
	&nec_cpu::i_jmp_far,      /* 0xea */
	&nec_cpu::i_jmp_d8,       /* 0xeb */
	&nec_cpu::i_inaldx,       /* 0xec */
	&nec_cpu::i_inaxdx,       /* 0xed */
	&nec_cpu::i_outdxal,      /* 0xee */
	&nec_cpu::i_outdxax,      /* 0xef */
	&nec_cpu::i_lock,         /* 0xf0 */
	&nec_cpu::i_invalid,      /* 0xf1 */
	&nec_cpu::i_repne,        /* 0xf2 */
	&nec_cpu::i_repe,         /* 0xf3 */
	&nec_cpu::i_hlt,          /* 0xf4 */
	&nec_cpu::i_cmc,          /* 0xf5 */
	&nec_cpu::i_f6pre,        /* 0xf6 */
	&nec_cpu::i_f7pre,        /* 0xf7 */
	&nec_cpu::i_clc,          /* 0xf8 */
	&nec_cpu::i_stc,          /* 0xf9 */
	&nec_cpu::i_di,           /* 0xfa */
	&nec_cpu::i_ei,           /* 0xfb */
	&nec_cpu::i_cld,          /* 0xfc */
	&nec_cpu::i_std,          /* 0xfd */
	&nec_cpu::i_fepre,        /* 0xfe */
	&nec_cpu::i_ffpre         /* 0xff */
};

const nec_cpu::nec_ophandler nec_cpu::s_nec80_instruction[256] =
{
	&nec_cpu::i_nop_80,
	&nec_cpu::i_lxib_80,
	&nec_cpu::i_staxb_80,
	&nec_cpu::i_inxb_80,
	&nec_cpu::i_inrb_80,
	&nec_cpu::i_dcrb_80,
	&nec_cpu::i_mvib_80,
	&nec_cpu::i_rlc_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_dadb_80,
	&nec_cpu::i_ldaxb_80,
	&nec_cpu::i_dcxb_80,
	&nec_cpu::i_inrc_80,
	&nec_cpu::i_dcrc_80,
	&nec_cpu::i_mvic_80,
	&nec_cpu::i_rrc_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_lxid_80,
	&nec_cpu::i_staxd_80,
	&nec_cpu::i_inxd_80,
	&nec_cpu::i_inrd_80,
	&nec_cpu::i_dcrd_80,
	&nec_cpu::i_mvid_80,
	&nec_cpu::i_ral_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_dadd_80,
	&nec_cpu::i_ldaxd_80,
	&nec_cpu::i_dcxd_80,
	&nec_cpu::i_inre_80,
	&nec_cpu::i_dcre_80,
	&nec_cpu::i_mvie_80,
	&nec_cpu::i_rar_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_lxih_80,
	&nec_cpu::i_shld_80,
	&nec_cpu::i_inxh_80,
	&nec_cpu::i_inrh_80,
	&nec_cpu::i_dcrh_80,
	&nec_cpu::i_mvih_80,
	&nec_cpu::i_daa_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_dadh_80,
	&nec_cpu::i_lhld_80,
	&nec_cpu::i_dcxh_80,
	&nec_cpu::i_inrl_80,
	&nec_cpu::i_dcrl_80,
	&nec_cpu::i_mvil_80,
	&nec_cpu::i_cma_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_lxis_80,
	&nec_cpu::i_sta_80,
	&nec_cpu::i_inxs_80,
	&nec_cpu::i_inrm_80,
	&nec_cpu::i_dcrm_80,
	&nec_cpu::i_mvim_80,
	&nec_cpu::i_stc_80,
	&nec_cpu::i_nop_80,
	&nec_cpu::i_dads_80,
	&nec_cpu::i_lda_80,
	&nec_cpu::i_dcxs_80,
	&nec_cpu::i_inra_80,
	&nec_cpu::i_dcra_80,
	&nec_cpu::i_mvia_80,
	&nec_cpu::i_cmc_80,
	&nec_cpu::i_movbb_80,
	&nec_cpu::i_movbc_80,
	&nec_cpu::i_movbd_80,
	&nec_cpu::i_movbe_80,
	&nec_cpu::i_movbh_80,
	&nec_cpu::i_movbl_80,
	&nec_cpu::i_movbm_80,
	&nec_cpu::i_movba_80,
	&nec_cpu::i_movcb_80,
	&nec_cpu::i_movcc_80,
	&nec_cpu::i_movcd_80,
	&nec_cpu::i_movce_80,
	&nec_cpu::i_movch_80,
	&nec_cpu::i_movcl_80,
	&nec_cpu::i_movcm_80,
	&nec_cpu::i_movca_80,
	&nec_cpu::i_movdb_80,
	&nec_cpu::i_movdc_80,
	&nec_cpu::i_movdd_80,
	&nec_cpu::i_movde_80,
	&nec_cpu::i_movdh_80,
	&nec_cpu::i_movdl_80,
	&nec_cpu::i_movdm_80,
	&nec_cpu::i_movda_80,
	&nec_cpu::i_moveb_80,
	&nec_cpu::i_movec_80,
	&nec_cpu::i_moved_80,
	&nec_cpu::i_movee_80,
	&nec_cpu::i_moveh_80,
	&nec_cpu::i_movel_80,
	&nec_cpu::i_movem_80,
	&nec_cpu::i_movea_80,
	&nec_cpu::i_movhb_80,
	&nec_cpu::i_movhc_80,
	&nec_cpu::i_movhd_80,
	&nec_cpu::i_movhe_80,
	&nec_cpu::i_movhh_80,
	&nec_cpu::i_movhl_80,
	&nec_cpu::i_movhm_80,
	&nec_cpu::i_movha_80,
	&nec_cpu::i_movlb_80,
	&nec_cpu::i_movlc_80,
	&nec_cpu::i_movld_80,
	&nec_cpu::i_movle_80,
	&nec_cpu::i_movlh_80,
	&nec_cpu::i_movll_80,
	&nec_cpu::i_movlm_80,
	&nec_cpu::i_movla_80,
	&nec_cpu::i_movmb_80,
	&nec_cpu::i_movmc_80,
	&nec_cpu::i_movmd_80,
	&nec_cpu::i_movme_80,
	&nec_cpu::i_movmh_80,
	&nec_cpu::i_movml_80,
	&nec_cpu::i_hlt_80,
	&nec_cpu::i_movma_80,
	&nec_cpu::i_movab_80,
	&nec_cpu::i_movac_80,
	&nec_cpu::i_movad_80,
	&nec_cpu::i_movae_80,
	&nec_cpu::i_movah_80,
	&nec_cpu::i_moval_80,
	&nec_cpu::i_movam_80,
	&nec_cpu::i_movaa_80,
	&nec_cpu::i_addb_80,
	&nec_cpu::i_addc_80,
	&nec_cpu::i_addd_80,
	&nec_cpu::i_adde_80,
	&nec_cpu::i_addh_80,
	&nec_cpu::i_addl_80,
	&nec_cpu::i_addm_80,
	&nec_cpu::i_adda_80,
	&nec_cpu::i_adcb_80,
	&nec_cpu::i_adcc_80,
	&nec_cpu::i_adcd_80,
	&nec_cpu::i_adce_80,
	&nec_cpu::i_adch_80,
	&nec_cpu::i_adcl_80,
	&nec_cpu::i_adcm_80,
	&nec_cpu::i_adca_80,
	&nec_cpu::i_subb_80,
	&nec_cpu::i_subc_80,
	&nec_cpu::i_subd_80,
	&nec_cpu::i_sube_80,
	&nec_cpu::i_subh_80,
	&nec_cpu::i_subl_80,
	&nec_cpu::i_subm_80,
	&nec_cpu::i_suba_80,
	&nec_cpu::i_sbbb_80,
	&nec_cpu::i_sbbc_80,
	&nec_cpu::i_sbbd_80,
	&nec_cpu::i_sbbe_80,
	&nec_cpu::i_sbbh_80,
	&nec_cpu::i_sbbl_80,
	&nec_cpu::i_sbbm_80,
	&nec_cpu::i_sbba_80,
	&nec_cpu::i_anab_80,
	&nec_cpu::i_anac_80,
	&nec_cpu::i_anad_80,
	&nec_cpu::i_anae_80,
	&nec_cpu::i_anah_80,
	&nec_cpu::i_anal_80,
	&nec_cpu::i_anam_80,
	&nec_cpu::i_anaa_80,
	&nec_cpu::i_xrab_80,
	&nec_cpu::i_xrac_80,
	&nec_cpu::i_xrad_80,
	&nec_cpu::i_xrae_80,
	&nec_cpu::i_xrah_80,
	&nec_cpu::i_xral_80,
	&nec_cpu::i_xram_80,
	&nec_cpu::i_xraa_80,
	&nec_cpu::i_orab_80,
	&nec_cpu::i_orac_80,
	&nec_cpu::i_orad_80,
	&nec_cpu::i_orae_80,
	&nec_cpu::i_orah_80,
	&nec_cpu::i_oral_80,
	&nec_cpu::i_oram_80,
	&nec_cpu::i_oraa_80,
	&nec_cpu::i_cmpb_80,
	&nec_cpu::i_cmpc_80,
	&nec_cpu::i_cmpd_80,
	&nec_cpu::i_cmpe_80,
	&nec_cpu::i_cmph_80,
	&nec_cpu::i_cmpl_80,
	&nec_cpu::i_cmpm_80,
	&nec_cpu::i_cmpa_80,
	&nec_cpu::i_rnz_80,
	&nec_cpu::i_popb_80,
	&nec_cpu::i_jnz_80,
	&nec_cpu::i_jmp_80,
	&nec_cpu::i_cnz_80,
	&nec_cpu::i_pushb_80,
	&nec_cpu::i_adi_80,
	&nec_cpu::i_rst0_80,
	&nec_cpu::i_rz_80,
	&nec_cpu::i_ret_80,
	&nec_cpu::i_jz_80,
	&nec_cpu::i_jmp_80,
	&nec_cpu::i_cz_80,
	&nec_cpu::i_call_80,
	&nec_cpu::i_aci_80,
	&nec_cpu::i_rst1_80,
	&nec_cpu::i_rnc_80,
	&nec_cpu::i_popd_80,
	&nec_cpu::i_jnc_80,
	&nec_cpu::i_out_80,
	&nec_cpu::i_cnc_80,
	&nec_cpu::i_pushd_80,
	&nec_cpu::i_sui_80,
	&nec_cpu::i_rst2_80,
	&nec_cpu::i_rc_80,
	&nec_cpu::i_ret_80,
	&nec_cpu::i_jc_80,
	&nec_cpu::i_in_80,
	&nec_cpu::i_cc_80,
	&nec_cpu::i_call_80,
	&nec_cpu::i_sbi_80,
	&nec_cpu::i_rst3_80,
	&nec_cpu::i_rpo_80,
	&nec_cpu::i_poph_80,
	&nec_cpu::i_jpo_80,
	&nec_cpu::i_xthl_80,
	&nec_cpu::i_cpo_80,
	&nec_cpu::i_pushh_80,
	&nec_cpu::i_ani_80,
	&nec_cpu::i_rst4_80,
	&nec_cpu::i_rpe_80,
	&nec_cpu::i_pchl_80,
	&nec_cpu::i_jpe_80,
	&nec_cpu::i_xchg_80,
	&nec_cpu::i_cpe_80,
	&nec_cpu::i_calln_80,
	&nec_cpu::i_xri_80,
	&nec_cpu::i_rst5_80,
	&nec_cpu::i_rp_80,
	&nec_cpu::i_popf_80,
	&nec_cpu::i_jp_80,
	&nec_cpu::i_di_80,
	&nec_cpu::i_cp_80,
	&nec_cpu::i_pushf_80,
	&nec_cpu::i_ori_80,
	&nec_cpu::i_rst6_80,
	&nec_cpu::i_rm_80,
	&nec_cpu::i_sphl_80,
	&nec_cpu::i_jm_80,
	&nec_cpu::i_ei_80,
	&nec_cpu::i_cm_80,
	&nec_cpu::i_call_80,
	&nec_cpu::i_cpi_80,
	&nec_cpu::i_rst7_80
};
