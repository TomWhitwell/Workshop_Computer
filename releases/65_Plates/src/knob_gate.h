#pragma once

#include <cstdint>

namespace plates
{

// After a mode switch, ignore a knob until it is moved. Then apply its
// absolute position immediately. This is deliberately simpler than a
// soft-takeover pickup: the first movement may jump to the knob's position.
class KnobGate
{
public:
	void Arm(uint16_t current)
	{
		armed_ = current;
		waiting_ = true;
	}

	bool Allows(uint16_t current)
	{
		if (!waiting_)
		{
			return true;
		}
		const uint16_t distance = current > armed_
			? static_cast<uint16_t>(current - armed_)
			: static_cast<uint16_t>(armed_ - current);
		if (distance > kThreshold)
		{
			waiting_ = false;
			return true;
		}
		return false;
	}

private:
	static constexpr uint16_t kThreshold = 16;
	uint16_t armed_ = 0;
	bool waiting_ = false;
};

} // namespace plates
