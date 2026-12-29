#pragma once

#include <mutex>
#include <atomic>

#include "conditionvariable.h"
#include "trigger.h"

namespace dsp56k
{
	class Semaphore
	{
	public:
		explicit Semaphore (const uint32_t _count = 0) : m_count(_count) 
	    {
	    }
	    
	    void notify(const uint32_t _count = 1)
		{
			{
		        Lock lock(m_mutex);
		        m_count += _count;
			}

			//notify the waiting thread
	        m_cv.notify_one();
	    }

		void notifyAll(const uint32_t _count)
		{
			{
				Lock lock(m_mutex);
				m_count += _count;
			}

			m_cv.notify_all();
		}

	    void wait(const uint32_t _count = 1)
		{
	        Lock lock(m_mutex);

            // wait on the mutex until notify is called
			m_cv.wait(lock, [&]()
			{
				return m_count >= _count;
			});

			m_count -= _count;
	    }
	private:
		using Lock = std::unique_lock<std::mutex>;
	    std::mutex m_mutex;
	    ConditionVariable m_cv;
	    uint32_t m_count;
	};

	class SpscSemaphore
	{
	public:
		explicit SpscSemaphore(const int _count = 0) : m_count(_count)
		{
		}

		void notify()
		{
			const int prev = m_count.fetch_add(1, std::memory_order_release);
	        if (prev < 0)
	            m_sem.notify();
		}

		void wait()
		{
			const auto count = m_count.fetch_sub(1, std::memory_order_acquire);
			if (count < 1)
				m_sem.wait();
		}
	private:
		std::atomic<int> m_count;
		Trigger m_sem;
	};

	/*	Twonk: the whole machine runs on one thread here, so nothing ever waits for another one and the count is a
		plain integer. The atomic one cost a tenth of the time on a Cortex-A72. A wait that would block could never be
		woken, which is the same as before.
	*/
	class SpscSemaphoreWithCount
	{
	public:
		SpscSemaphoreWithCount() : m_count(0) {}
		explicit SpscSemaphoreWithCount(const int _count) : m_count(_count) {}
		void notify()							{ ++m_count; }
		void notify(const uint32_t _count)		{ m_count += static_cast<int>(_count); }
		void wait()								{ --m_count; }
		void wait(const uint32_t _count)		{ m_count -= static_cast<int>(_count); }
		bool tryWait()							{ if(m_count <= 0) return false; --m_count; return true; }
	private:
		int m_count;
	};
	
	class NopSemaphore
	{
	public:
		explicit NopSemaphore (const uint32_t _count = 0)	{}
	    void notify(uint32_t _count = 1)					{}
		void wait(uint32_t _count = 1)						{}
		bool tryWait()									{return true;}
	};
};
