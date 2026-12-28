// Fixed-point Plaits Wavetable engine.
//
// Derived from DMDaudio/plaits-on-models (MIT) and Plaits/stmlib by
// Emilie Gillet (MIT). See THIRD_PARTY_NOTICES.md.

#include "engines/wavetable_engine.h"

#include "engines/fixed_math.h"
#include "engines/wavetable_tables.h"

#include <cstdint>

namespace
{

#ifndef WT_BLOCK
#define WT_BLOCK 12
#endif

#define WT_NEW (-1)

// 0..127 -> Q16 (127 -> 65535)
static inline int32_t k16(int x)
{
	return (x * 33026) >> 6;
}

static void wt_init(macro_wavetable* w)
{
	*w = {};
	w->f = 4934440u; // previous_f0_ = a0
	w->pre[0] = WT_NEW;
}

// InterpolateWaveHermite over a wave (Q8 out), at sample i (0..127) and
// fraction f (Q31).
static inline int32_t wt_hermite(const int16_t* t, int32_t i, int32_t f)
{
	const int32_t xm1 = t[i] << 8;
	const int32_t x0 = t[i + 1] << 8;
	const int32_t x1 = t[i + 2] << 8;
	const int32_t x2 = t[i + 3] << 8;
	const int32_t c = (x1 - xm1) >> 1;
	const int32_t v = x0 - x1;
	const int32_t w = c + v;
	const int32_t a = w + v + ((x2 - x0) >> 1);
	const int32_t bn = w + a;
	return fmac1(fmac1(fmac1(a, f) - bn, f) + c, f) + x0;
}

static inline const int16_t* wt_wave(int x, int y, int z)
{
	const int i = x + y * 8;
	return wt_waves + 132 * (z < 3 ? z * 64 + i : wt_bank3[i]);
}

// Clamp(): a fraction (Q24) pushed towards 0 or 1, (f - 0.5) x 16 + 0.5
// within 0..1.
static inline int32_t wt_snap(int32_t f)
{
	const int32_t v = ((f - (1 << 23)) << 4) + (1 << 23);
	return v < 0 ? 0 : v > (1 << 24) ? 1 << 24 : v;
}

static void wt_render(macro_wavetable* __restrict w, const uint8_t* p,
                      uint32_t inc, int32_t* __restrict out,
                      int32_t* __restrict aux, int n)
{
	static const int32_t lg[3] = {-21098, -21098, -4850}; // log2(1-0.2), (1-0.2), (1-0.05), Q16

	int32_t knob[3], tg[3], d[3], cur[3], q, lpc, i, k, sh, z;
	uint32_t f = w->f, ph = w->phase, in, r16;
	int32_t fd, prev = w->prev, dlp = w->dlp;

	knob[0] = k16(p[2]) * 7 << 8; // TIMBRE, x 6.9999, Q24
	knob[1] = k16(p[3]) * 7 << 8; // MORPH
	knob[2] = k16(p[1]) * 7 << 8; // HARMONICS
	for (k = 0; k < 3; ++k)
	{
		knob[k] -= knob[k] >> 16; // (7 - 0.0001)
	}

	if (w->pre[0] == WT_NEW) // the engine just started: no sweep
	{
		for (k = 0; k < 3; ++k)
		{
			w->pre[k] = w->tgt[k] = w->lp[k] = knob[k];
		}
	}

	for (k = 0; k < 3; ++k)
	{
		const int32_t cp = 65536 - static_cast<int32_t>(exp2_q16(lg[k] * n / WT_BLOCK));
		w->pre[k] += ((knob[k] - w->pre[k]) >> 8) * (cp >> 2) >> 6;
	}

	q = w->pre[2] - (3 << 24); // quantization: Z - 3 in 0..1, Q24
	q = q < 0 ? 0 : q > (1 << 24) ? 1 << 24 : q;

	{
		// 2 f0 (4 - 3 quantization) in 0.01 .. 0.1, Q31; f0 = inc / 2^32
		const uint32_t m = (4u << 24) - 3u * static_cast<uint32_t>(q); // Q24, 1..4
		const uint32_t c = mulhi_u32(inc, m << 5) << 3; // f0 m x 2, Q31
		lpc = c < 21474836u ? 21474836 : c > 214748365u ? 214748365 : static_cast<int32_t>(c);
	}

	for (k = 0; k < 3; ++k) // the target, its fraction snapped
	{
		const int32_t ip = w->pre[k] & ~0xffffff;
		int32_t fr = w->pre[k] & 0xffffff;
		fr += fmac1(wt_snap(fr) - fr, q >= (1 << 24) ? 0x7fffffff : q << 7);
		tg[k] = ip + fr;
		d[k] = (tg[k] - w->tgt[k]) / n;
		cur[k] = w->tgt[k];
		w->tgt[k] = tg[k];
	}

	fd = (static_cast<int32_t>(inc) - static_cast<int32_t>(f)) / n;

	// y = d / (128 f), table units a table step, Q8: d x 2^25 / inc.
	for (z = 0, in = inc; !(in & 0x80000000u); ++z)
	{
		in <<= 1;
	}
	r16 = 0xffffffffu / (in >> 16);
	sh = z - 12;

	{
		const int32_t g31 = 2040109466 - static_cast<int32_t>(inc >> 1); // 0.95 - f0, Q31
		for (i = 0; i < n; ++i)
		{
			int32_t xi, yi, zi, xf, yf, zf, pi, pf, z0, z1;
			int32_t a0, a1, b0, b1, m0, m1, mix, dd, y, c;

			f += static_cast<uint32_t>(fd);
			for (k = 0; k < 3; ++k)
			{
				cur[k] += d[k];
				w->lp[k] += fmac1(cur[k] - w->lp[k], lpc);
			}

			xi = w->lp[0] >> 24; xf = (w->lp[0] & 0xffffff) << 7;
			yi = w->lp[1] >> 24; yf = (w->lp[1] & 0xffffff) << 7;
			zi = w->lp[2] >> 24; zf = (w->lp[2] & 0xffffff) << 7;
			if (xi > 6) { xi = 6; xf = 0x7fffffff; }
			if (yi > 6) { yi = 6; yf = 0x7fffffff; }
			if (zi > 6) { zi = 6; zf = 0x7fffffff; }

			ph += f;
			pi = static_cast<int32_t>(ph >> 25);
			pf = static_cast<int32_t>((ph << 7) >> 1); // fraction of a table step, Q31
			z0 = zi >= 4 ? 7 - zi : zi;
			z1 = zi + 1 >= 4 ? 6 - zi : zi + 1;

			a0 = wt_hermite(wt_wave(xi, yi, z0), pi, pf);
			a1 = wt_hermite(wt_wave(xi + 1, yi, z0), pi, pf);
			a0 += fmac1(a1 - a0, xf);
			b0 = wt_hermite(wt_wave(xi, yi + 1, z0), pi, pf);
			b1 = wt_hermite(wt_wave(xi + 1, yi + 1, z0), pi, pf);
			b0 += fmac1(b1 - b0, xf);
			m0 = a0 + fmac1(b0 - a0, yf);

			a0 = wt_hermite(wt_wave(xi, yi, z1), pi, pf);
			a1 = wt_hermite(wt_wave(xi + 1, yi, z1), pi, pf);
			a0 += fmac1(a1 - a0, xf);
			b0 = wt_hermite(wt_wave(xi, yi + 1, z1), pi, pf);
			b1 = wt_hermite(wt_wave(xi + 1, yi + 1, z1), pi, pf);
			b0 += fmac1(b1 - b0, xf);
			m1 = a0 + fmac1(b0 - a0, yf);

			mix = m0 + fmac1(m1 - m0, zf); // Q8
			dd = mix - prev;
			prev = mix;
			y = fmac1(dd << 6, static_cast<int32_t>(r16 << 14));
			y = sh >= 0 ? y << sh : y >> -sh;
			c = f >= (1u << 25) ? 0x7fffffff : static_cast<int32_t>(f << 6); // min(128 f, 1)
			dlp += fmac1(y - dlp, c);
			out[i] = fmac1(dlp << 2, g31) >> 5; // x (0.95 - f) / 1024, Q15
			aux[i] = (out[i] / 1024) * 1024; // int(x 32) / 32
		}
	}

	w->f = inc;
	w->phase = ph;
	w->prev = prev;
	w->dlp = dlp;
}

} // namespace

void WavetableEngine::Init()
{
	wt_init(&wt_);
}

void WavetableEngine::Render(uint32_t inc, uint8_t harm, uint8_t timb,
                             uint8_t morph, int32_t* out, int32_t* aux,
                             int n)
{
	const uint8_t p[4] = {0, harm, timb, morph};
	wt_render(&wt_, p, inc, out, aux, n);
}
