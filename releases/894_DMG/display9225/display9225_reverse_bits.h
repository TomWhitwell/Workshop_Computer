#pragma once

template <unsigned Bits = 32>
inline constexpr uint32_t reverse_bits(uint32_t x)
{
    uint32_t result = 0;

    for (uint32_t i = 0; i < Bits; i++) {
        result = (result << 1) | (x & 1);
        x >>= 1;
    }

    return result;
}