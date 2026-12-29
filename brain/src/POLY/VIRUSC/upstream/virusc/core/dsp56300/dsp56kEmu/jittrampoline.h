#pragma once

#include <cstdint>
#include <vector>

#include "jitasmjithelpers.h"
#include "jittypes.h"

#include "asmjit/core/jitruntime.h"

namespace dsp56k
{
	class DSP;

	class JitTrampoline
	{
	public:
		typedef void (*TExecLoopFunc)(DSP*, uint32_t) noexcept;				// DSP, iteration count
		typedef void (*TExecOneFunc)(JitDspPtr*, TWord, TJitFunc) noexcept;	// DspRegs, PC, function to be called

		static constexpr uint32_t UnrollShift = 3;
		static constexpr uint32_t UnrollSize = 1<<UnrollShift;

		JitTrampoline(DSP& _dsp);

		/*	Twonk: runs blocks one after the other in generated code, as long as nothing but blocks is to be run: until a
			peripheral is due, an interrupt is taken, _limit instructions have been counted, or the PC is in the range
			that execUntil's caller looks at itself, or beyond P memory. Runs none at all if that is so at once.
		*/
		struct RunRange { uint64_t limit; uint32_t watchFirst, watchCount, sizeP, pad; const void* periphFunc; const void* targetClock; };
		typedef void (*TRunFunc)(DSP*, const RunRange*) noexcept;
		void run(DSP* _dsp, const RunRange& _range) noexcept
		{
#ifdef HAVE_ARM64
			++m_running;
			RunRange range(_range);
			range.periphFunc = m_periphFunc;
			range.targetClock = m_targetClock;
			m_funcRun(_dsp, &range);
			stopped();
#endif
		}

		void generateCode()
		{
#ifdef HAVE_ARM64
			generateRunFunc();
#endif
#ifndef HAVE_ARM64
			generateExecLoopFunc();
#endif
			generateExecOneFunc();
		}

		void exec(DSP* _dsp, uint32_t _count) noexcept
		{
#ifdef HAVE_ARM64
			execMany(_dsp, _count);
#else
			assert(((_count >> UnrollShift) << UnrollShift) == _count);
			++m_running;
			m_funcExecLoop(_dsp, _count >> UnrollShift);
			stopped();
#endif
		}

		void execOne(JitDspPtr* _jit, const TWord _pc, const TJitFunc _func) noexcept
		{
			++m_running;
			m_funcExecOne(_jit, _pc, _func);
			stopped();
		}

		/*	Generated code calls peripherals and external bus devices, and those can destroy blocks by writing P memory. The
			block that made the call can be one of them, or it jumps to one of them when it ends, so the code of a destroyed
			block is released once no generated code runs anymore.
		*/
		void releaseCode(TJitFunc _func);

	private:
		void stopped() noexcept
		{
			if(!--m_running && !m_retiredCode.empty())
				releaseRetiredCode();
		}

		void releaseRetiredCode() noexcept;

		void initCodeHolder(asmjit::CodeHolder& _codeHolder);
		void generateExecLoopFunc();
		void generateExecOneFunc();
		void generateRunFunc();
		static void execMany(DSP* _dsp, uint32_t _count) noexcept;

		DSP& m_dsp;
		asmjit::JitRuntime m_runtime;
		AsmJitLogger m_logger;
		AsmJitErrorHandler m_errorHandler;
		TExecLoopFunc m_funcExecLoop = nullptr;
		TExecOneFunc m_funcExecOne = nullptr;
		TRunFunc m_funcRun = nullptr;
		const void* m_periphFunc = nullptr;
		const void* m_targetClock = nullptr;

		uint32_t m_running = 0;					// exec and execOne nest, generated code runs while this is not zero
		std::vector<TJitFunc> m_retiredCode;
	};
}
