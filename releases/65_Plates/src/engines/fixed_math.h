#pragma once

#include <cstdint>

// Small fixed-point helpers shared by the engine ports.
//
// The reference fixed-point code uses a 64-bit multiply for its Q31
// multiply-accumulate. On the RP2040 that lands in the 64-bit software
// helpers. This version computes the same rounded Q31 result from a 32x32
// high multiply built out of 16x16 products.

inline uint32_t mulhi_u32(uint32_t a, uint32_t b)
{
	const uint32_t ah = a >> 16;
	const uint32_t al = a & 0xffff;
	const uint32_t bh = b >> 16;
	const uint32_t bl = b & 0xffff;
	const uint32_t m1 = ah * bl;
	const uint32_t m2 = al * bh;
	const uint32_t lo = al * bl;
	return ah * bh + (m1 >> 16) + (m2 >> 16) +
	       (((m1 & 0xffff) + (m2 & 0xffff) + (lo >> 16)) >> 16);
}

// a * x / 2^31, rounded, matching the reference's
// (((int64_t)a * x >> 23) + 128) >> 8.
inline int32_t fmac1(int32_t a, int32_t x)
{
	const uint32_t ua = static_cast<uint32_t>(a);
	const uint32_t ux = static_cast<uint32_t>(x);

	const uint32_t lo = ua * ux;
	uint32_t hi = mulhi_u32(ua, ux);

	// Convert the unsigned high word to the signed product's high word.
	if (a < 0) hi -= ux;
	if (x < 0) hi -= ua;

	// Add 0x40000000 for rounding, carrying into the high word.
	const uint32_t lo2 = lo + 0x40000000u;
	hi += (lo2 < lo) ? 1u : 0u;

	// (product >> 31), keeping the low word's top bit as result bit 0.
	return static_cast<int32_t>((hi << 1) | (lo2 >> 31));
}

// Reference version, for host tests only.
inline int32_t fmac1_ref(int32_t a, int32_t x)
{
	return static_cast<int32_t>(
		(((static_cast<int64_t>(a) * x) >> 23) + 128) >> 8);
}

// 2^t for t in 0..1 (Q16), as Q16 (65536..131071).
inline uint32_t exp2_frac(uint32_t t)
{
	return 65536 + ((t * (45416 + ((t * (15831 + ((t * (3392 + ((t * 897) >> 16))) >> 16))) >> 16))) >> 16);
}

// 2^x, x Q16 (any sign), as Q16.
inline uint32_t exp2_q16(int32_t x)
{
	const int32_t e = x >> 16;
	const uint32_t y = exp2_frac(static_cast<uint32_t>(x) & 0xffff);
	if (e >= 0)
	{
		return e > 14 ? 0x7fffffffu : y << e;
	}
	return e < -16 ? 0 : y >> -e;
}

// The phase increment whose log2 is x (Q16): 2^x, saturating at 0xffffffff.
inline uint32_t inc_of_log2(int32_t x)
{
	const int32_t e = x >> 16;
	const uint32_t y = exp2_frac(static_cast<uint32_t>(x) & 0xffff);
	if (x >= (32 << 16))
	{
		return 0xffffffffu;
	}
	if (e >= 16)
	{
		return y << (e - 16);
	}
	return e < -1 ? 0 : y >> (16 - e);
}
