/*
 * Answer-clip filename selection for TRUNK LINE.
 *
 * Pure header-only helpers so the same rules are used by the firmware (core 0)
 * and the host tests.
 *
 * Root-directory rules:
 *   - exact names 0.wav .. 9.wav (case-insensitive) map to that called last digit
 *   - if there is no exact match, pick at random from every root WAV file
 *   - the random fallback never picks the clip that just played when another
 *     clip is available
 */
#ifndef TRUNK_CLIP_LOGIC_H
#define TRUNK_CLIP_LOGIC_H

#include <stdint.h>
#include <strings.h>

namespace trunk {

inline uint32_t nextClipRandom(uint32_t& state)
{
	uint32_t x = state ? state : 0x12345678u;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	state = x;
	return x;
}

inline int findClipForDigit(const char* const* names, int count, uint8_t digit)
{
	if (!names || digit > 9) return -1;
	char target[6] = { (char)('0' + digit), '.', 'w', 'a', 'v', '\0' };
	for (int i = 0; i < count; i++) {
		if (names[i] && strcasecmp(names[i], target) == 0)
			return i;
	}
	return -1;
}

inline int pickClipIndex(const char* const* names, int count, uint8_t digit,
                         int lastPlayed, uint32_t& rng)
{
	if (!names || count <= 0) return -1;
	int exact = findClipForDigit(names, count, digit);
	if (exact >= 0) return exact;
	if (count == 1) return 0;
	int idx = (int)(nextClipRandom(rng) % (uint32_t)count);
	if (idx == lastPlayed) idx = (idx + 1) % count;
	return idx;
}

} // namespace trunk

#endif
