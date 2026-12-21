#pragma once

#include <cstdint>

#include "hardware/sync.h"
#include "pico/platform.h"

// Single-producer / single-consumer ring of stereo audio blocks.
//
// Producer: core 1 (DSP). Consumer: core 0 (ComputerCard audio callback).
// The producer writes a block and then publishes it by advancing head_.
// The consumer reads a block and releases it by advancing tail_.
//
// The buffer is deliberately power-of-two sized so the index wrap is a mask.
// No locks are used: the only shared state is the two 32-bit volatile indices,
// with a memory barrier on each side of the hand-off.

class AudioRing
{
public:
	static constexpr int kBlockSize = 24;  // 0.5 ms at 48 kHz
	static constexpr int kNumBlocks = 16;  // 8 ms, enough to cover a flash save

	static_assert((kNumBlocks & (kNumBlocks - 1)) == 0,
	              "kNumBlocks must be a power of two");

	struct Block
	{
		int32_t out[kBlockSize];
		int32_t aux[kBlockSize];
	};

	void Init()
	{
		head_ = 0;
		tail_ = 0;
	}

	bool HasSpace() const
	{
		return static_cast<uint32_t>(head_ - tail_) < kNumBlocks;
	}

	bool HasData() const
	{
		return head_ != tail_;
	}

	Block* WriteBlock()
	{
		return &blocks_[head_ & (kNumBlocks - 1)];
	}

	const Block* ReadBlock() const
	{
		return &blocks_[tail_ & (kNumBlocks - 1)];
	}

	void PublishWrite()
	{
		__dmb();
		head_ = head_ + 1;
	}

	void ReleaseRead()
	{
		__dmb();
		tail_ = tail_ + 1;
	}

private:
	Block blocks_[kNumBlocks];
	volatile uint32_t head_ = 0;
	volatile uint32_t tail_ = 0;
};

// Consumer-side helper. It holds the current block until all of its samples
// have been read, so the producer cannot recycle it early.
class AudioRingReader
{
public:
	// Returns false on underrun. In that case out/aux repeat the last sample.
	bool Next(AudioRing& ring, int32_t& out, int32_t& aux)
	{
		if (index_ >= AudioRing::kBlockSize)
		{
			if (!ring.HasData())
			{
				out = last_out_;
				aux = last_aux_;
				return false;
			}
			block_ = ring.ReadBlock();
			index_ = 0;
		}

		out = block_->out[index_];
		aux = block_->aux[index_];
		last_out_ = out;
		last_aux_ = aux;

		if (++index_ >= AudioRing::kBlockSize)
		{
			ring.ReleaseRead();
		}
		return true;
	}

private:
	const AudioRing::Block* block_ = nullptr;
	int index_ = AudioRing::kBlockSize;
	int32_t last_out_ = 0;
	int32_t last_aux_ = 0;
};
