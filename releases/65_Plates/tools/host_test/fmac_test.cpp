// Compare the fast 32-bit Q31 multiply against the reference 64-bit version.

#include "engines/fixed_math.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace
{

uint32_t g_rng = 0x12345678u;

uint32_t NextRandom()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 17;
	g_rng ^= g_rng << 5;
	return g_rng;
}

bool Check(int32_t a, int32_t x)
{
	const int32_t expected = fmac1_ref(a, x);
	const int32_t actual = fmac1(a, x);
	if (expected != actual)
	{
		printf("MISMATCH a=%d x=%d expected=%d actual=%d\n", a, x, expected,
		       actual);
		return false;
	}
	return true;
}

} // namespace

int main()
{
	const int32_t edges[] = {
		0, 1, -1, 2, -2, 3, -3, 7, -7, 127, -127, 128, -128,
		255, -255, 256, -256, 32767, -32768, 65535, -65536,
		0x7fffffff, -0x7fffffff - 1,
	};

	for (int32_t a : edges)
	{
		for (int32_t x : edges)
		{
			if (!Check(a, x)) return 1;
		}
	}

	constexpr int kIterations = 5000000;
	for (int i = 0; i < kIterations; ++i)
	{
		const int32_t a = static_cast<int32_t>(NextRandom());
		const int32_t x = static_cast<int32_t>(NextRandom());
		if (!Check(a, x)) return 1;
	}

	printf("fmac1: %d random pairs + edge cases match the 64-bit reference\n",
	       kIterations);
	return 0;
}
