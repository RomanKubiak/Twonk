#pragma once

#include <memory>

#include "types.h"

#include <set>
#include <vector>
#include <unordered_map>

#include "debuggerinterface.h"

#include "jitblockchain.h"
#include "jitcacheentry.h"
#include "jitconfig.h"
#include "jitdspmode.h"
#include "jitruntimedata.h"
#include "jittrampoline.h"

namespace asmjit
{
	inline namespace ASMJIT_ABI_NAMESPACE
	{
		class JitRuntime;
		class CodeHolder;
	}
}

namespace dsp56k
{
	struct DspRegs;
	struct JitBlockInfo;
	class DSP;
	class JitBlock;
	class JitProfilingSupport;
	struct JitBlockEmitter;

	class Jit final
	{
	public:
		explicit Jit(DSP& _dsp);
		~Jit();

		DSP& dsp() { return m_dsp; }

		void exec(const TWord _pc)
		{
			m_currentChain->exec(_pc);
		}

		static Jit* toJitPtr(DspRegs* _regs);
		void notifyProgramMemWrite(const TWord _offset);

		void run(TWord _pc) noexcept;
		void runCheckPMemWrite(TWord _pc) noexcept;
		void runCheckPMemWriteAndModeChange(TWord _pc) noexcept;
		void runCheckModeChange(TWord _pc) noexcept;
		void runCheckLoopEnd(TWord _pc) noexcept;

		const JitConfig& getConfig() const { return m_config; }
		JitConfig getConfig(TWord _pc) const;
		void setConfig(const JitConfig& _config) { m_config = _config; }
		void resetHW();
		const std::map<TWord, TWord>& getLoops() const { return m_loops; }
		const std::set< TWord>& getLoopEnds() const { return m_loopEnds; }

		static TJitFunc updateRunFunc(const JitCacheEntry& e);

		auto* getRuntime() { return m_rt; }
		auto& getRuntimeData() { return m_runtimeData; }
		const auto& getVolatileP()  { return m_volatileP; }
		auto* getProfilingSupport() const { return m_profiling.get(); }

		bool isVolatileWithin(const TWord _first, const TWord _end) const
		{
			const auto it = m_volatileP.lower_bound(_first);
			return it != m_volatileP.end() && *it < _end;
		}
		bool isVolatileP(const TWord _pc) const
		{
			return m_volatileP.find(_pc) != m_volatileP.end();
		}

		void create(TWord _pc, bool _execute);
		void recreate(TWord _pc);

		void addLoop(const JitBlockInfo& _info);
		void addLoop(TWord _begin, TWord _end);
		void removeLoop(const JitBlockInfo& _info);
		void removeLoop(TWord _begin);

		void destroy(TWord _pc);
		void destroyToRecreate(TWord _pc);

		void checkModeChange() noexcept;
		void checkLoopEnd() noexcept;

		void onDebuggerAttached(DebuggerInterface& _debugger) const;

		void destroyAllBlocks();

		JitBlockEmitter* acquireEmitter(JitConfig&& _config);
		JitBlockEmitter* acquireEmitter(TWord _pc);
		void releaseEmitter(JitBlockEmitter* _emitter);

		JitBlockRuntimeData* acquireBlockRuntimeData();
		void releaseBlockRuntimeData(JitBlockRuntimeData* _b);

		void onFuncsResized(const JitBlockChain& _chain) const;

		JitTrampoline& getTrampoline() { return m_trampoline; }

		/*	Lemus (machines/virusc): the recompiled code kept across a reset of the DSP (DSP::resetKeepingCode), so code
			met before isn't compiled again on the audio thread, while the DSP runs as a new one would.

			keepCode() takes P memory as the blocks were compiled from it and sets it to what a new DSP's holds (0, but
			for the words in _fresh, address and word). Where a block covers a word that differs from that, it holds
			the word with kKeptMark set, which no write can equal, so every first write to it is seen: a write of the
			word the block was compiled from keeps the block, any other throws it away, as always. Meanwhile:
			- a write over a kept block doesn't make its address volatile, and no address is volatile, as on a new DSP
			  (the boot writes its second loader over kept blocks at $30030; with those addresses volatile its loop ran
			  an instruction at a time, and the DSP saw each host word at another instruction);
			- no single instructions are kept for reuse by their opcode, which a new DSP hasn't either;
			- a block thrown away takes every block that jumps to it along (the boot loader at $100 overwrites code that
			  half the program calls).
			endKeepCode(), once the DSP's program is loaded: the words never written get a new DSP's, and the blocks of
			every word that differs go, so P memory is a new DSP's and every block matches it; the blocks thrown away
			meanwhile are compiled again where their code is back; then writes are as they always are.
			volatileAgain(), once the board is ready to play: the addresses volatile before keepCode are again, and so
			are those the boot wrote other code to than a kept block had (a word the firmware patches when a knob first
			moves: with no block across it, the patch replaces one instruction instead of compiling the routine around
			it again); the blocks that go are compiled again.
			abortKeepCode(), instead of endKeepCode() when the boot stopped before the program was loaded (the board
			switched off or replaced): the words never written go back to those the blocks were compiled from, so the
			code the boot didn't write over is kept as it was for the next reset, then as volatileAgain().
		*/
		static constexpr TWord kKeptMark = 0x01000000;
		void keepCode(const std::vector<std::pair<TWord, TWord>>& _fresh = {});
		bool keepsWord(const TWord _addr, const TWord _value) const
		{
			return _addr < m_keptP.size() && m_keptP[_addr] == (_value & 0xffffff);
		}
		void endKeepCode();
		void volatileAgain();
		void abortKeepCode();
		/*	Lemus: chains for DSP modes not met yet, made ahead with their tables grown, so that meeting one on the
			audio thread doesn't allocate and fill them there (about 1 ms, a third of a 128-sample block). Up to _count;
			used in the order met.
		*/
		void makeSpareChains(size_t _count);

		void onBlockDestroyed(JitBlockChain& _chain, const TWord _pc)
		{
			if(m_recordLost)
				m_keptLost.push_back({&_chain, _pc});
		}

	private:
		static constexpr TWord kNotKept = 0xffffffff;
		std::vector<TWord> m_keptP;		// per P address: the word its blocks were compiled from, or kNotKept
		std::vector<TWord> m_keptWords;	// the same as keepCode() found them
		std::set<TWord> m_keptVolatileP;	// m_volatileP as keepCode() found it
		std::map<TWord, TWord> m_keptChanged;	// addresses written over a kept block with another word, and that word
		bool m_recordLost = false;			// blocks thrown away go to m_keptLost
		std::vector<std::pair<TWord, TWord>> m_keptFresh;	// keepCode()'s _fresh, by address
		std::vector<std::unique_ptr<JitBlockChain>> m_spareChains;	// makeSpareChains()
		struct LostBlock { JitBlockChain* chain; TWord pc; };
		std::vector<LostBlock> m_keptLost;	// blocks thrown away since keepCode()

		void checkPMemWrite() noexcept;
		void moveLoopEnd(TWord _begin, TWord _end);

		DSP& m_dsp;
		JitTrampoline m_trampoline;

		asmjit::ASMJIT_ABI_NAMESPACE::JitRuntime* m_rt = nullptr;

		struct DspModeHash
		{
		    std::size_t operator () (const JitDspMode& m) const	{ return m.get(); }
		};

		std::unordered_map<JitDspMode, std::unique_ptr<JitBlockChain>, DspModeHash> m_chains;
		JitBlockChain* m_currentChain = nullptr;

		std::vector<TJitFunc> m_jitFuncs;
		std::set<TWord> m_volatileP;
		std::map<TWord, TWord> m_loops;
		std::set<TWord> m_loopEnds;

		std::unique_ptr<JitProfilingSupport> m_profiling;

		std::vector<JitBlockEmitter*> m_emitters;
		std::vector<JitBlockRuntimeData*> m_blockRuntimeDatas;

		JitConfig m_config;

		size_t m_maxUsedPAddress = 0;

		// the following data is accessed by JIT code at runtime, it NEEDS to be put last into this struct to be
		// able to use ARM relative addressing, see member ordering in dsp.h
		JitRuntimeData m_runtimeData;
	};
}
