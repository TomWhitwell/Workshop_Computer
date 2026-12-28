// Dub Warning — experimental self-oscillation version
// A lightweight playable siren, PT2399-style echo, and modulation source for the
// Music Thing Modular Workshop Computer.

#include "ComputerCard.h"
#include "hardware/clocks.h"

#include <stdint.h>

class DubWarning : public ComputerCard
{
public:
    static constexpr int32_t kEchoSize = 16384;
    static constexpr int32_t kMaxAudio = 2047;
    static constexpr int32_t kMinAudio = -2048;
    static constexpr int32_t kPulseLength = 1600;
    static constexpr int32_t kWheelLength = 24576;

    int16_t echo[kEchoSize] = {};

    uint32_t oscPhase = 0;
    uint32_t lfoPhase = 0;
    uint32_t wobblePhase = 0;
    uint32_t wheelPhase = 0;
    uint32_t noise = 0x12345678;

    int32_t echoWrite = 0;
    int32_t delayFilter = 0;
    int32_t smearFilter = 0;
    int32_t delayTimeQ12 = 760 * 4096;
    int32_t feedbackDcQ12 = 0;
    int32_t gateEnv = 0;
    int32_t hitEnv = 0;
    int32_t hitDecay = 8;
    int32_t gateDecayClock = 0;
    int32_t wheelTimer = 0;
    int32_t pulseTimer1 = 0;
    int32_t pulseTimer2 = 0;
    int32_t lastTone = 0;

    bool latched = true;

    virtual void ProcessSample()
    {
        const int32_t mainKnob = KnobVal(Knob::Main);
        const int32_t xKnob = KnobVal(Knob::X);
        const int32_t yKnob = KnobVal(Knob::Y);
        const int32_t mainControl = Connected(Input::Audio2) ? clampInt(AudioIn2() + 2048, 0, 4095) : mainKnob;
        const int32_t xPlay = tameUpperTravel(xKnob);
        const int32_t yPlay = tameUpperTravel(yKnob);
        const int32_t cvPitch = clamp12(AudioIn1()) + clamp12(CVIn1());
        const int32_t cvColor = clamp12(CVIn2());
        const int32_t switchPosition = SwitchVal();

        if(PulseIn1RisingEdge())
        {
            oscPhase = 0;
            gateEnv = 4095;
            hitEnv = 4095;
            hitDecay = 8;
            latched = true;
        }

        if(PulseIn2RisingEdge())
        {
            oscPhase = 0;
            lfoPhase = 0;
            hitEnv = 4095;
            hitDecay = 4;
            latched = true;
        }

        if(SwitchChanged() && switchPosition == Switch::Down)
        {
            oscPhase = 0;
            lfoPhase = 0;
            wheelPhase = 0;
            wheelTimer = kWheelLength;
            gateEnv = 4095;
            hitEnv = 4095;
            hitDecay = 8;
            latched = true;
        }

        if(switchPosition == Switch::Down && wheelTimer > 0)
        {
            latched = true;
        }
        else if(switchPosition == Switch::Middle)
        {
            // Follow the incoming gate level, while keeping attack/reset
            // events above restricted to rising edges.
            latched = PulseIn1();
            if(latched)
            {
                gateEnv = 4095;
            }
        }

        if(!latched && gateEnv > 0)
        {
            gateDecayClock += 1;

            if(gateDecayClock >= 6)
            {
                gateEnv -= 1;
                gateDecayClock = 0;
            }
        }
        else
        {
            gateDecayClock = 0;
        }

        if(hitEnv > 0)
        {
            hitEnv -= hitDecay;
        }

        if(gateEnv < 0)
        {
            gateEnv = 0;
        }

        if(hitEnv < 0)
        {
            hitEnv = 0;
        }

        const bool wheelActive = wheelTimer > 0;
        const int32_t wheelEnv = wheelActive ? clampInt(wheelTimer >> 2, 0, 4095) : 0;

        if(wheelTimer > 0)
        {
            wheelTimer -= 1;
        }

        const int32_t lfoRate = 120 + ((xPlay * xPlay) >> 8);
        // Gentle wow: roughly 0.2–0.35 Hz at 48 kHz.
        const int32_t wobbleRate = 18000 + (yPlay * 4);
        const int32_t wheelRate = 90000000 + (xPlay << 14);
        lfoPhase += (uint32_t)lfoRate;
        wobblePhase += (uint32_t)wobbleRate;
        wheelPhase += (uint32_t)wheelRate;

        const int32_t lfo = triangle(lfoPhase);
        const int32_t wobble = triangle(wobblePhase);
        const int32_t wheelTrill = triangle(wheelPhase);
        const int32_t bend = wheelActive ? wheelTrill : (switchPosition == Switch::Up ? lfo : -lfo);
        const int32_t baseStep = 2500000 + ((mainControl * mainControl) << 2);
        const int32_t wheelDrop = wheelActive ? ((kWheelLength - wheelTimer) << 10) : 0;
        const int32_t sweepStep = wheelActive ? ((xPlay + 2048) * bend) << 3 : (xPlay * bend) << 2;
        const int32_t cvStep = cvPitch << 12;
        const uint32_t phaseStep = (uint32_t)clampInt(baseStep + sweepStep + cvStep + wheelDrop, 250000, 140000000);
        oscPhase += phaseStep;

        const int32_t tri = triangle(oscPhase);
        const int32_t square = (oscPhase & 0x80000000u) ? 2047 : -2048;
        const int32_t shape = clampInt(1900 + (cvColor >> 2), 800, 3300);
        int32_t tone = ((tri * (4095 - shape)) + (square * shape)) >> 12;

        noise = (noise * 1664525u) + 1013904223u;
        tone += (((int32_t)(noise >> 21) - 1024) * (hitEnv >> 7)) >> 6;

        const int32_t drive = 4300 + ((cvColor + 2048) >> 3);
        tone = softClip((tone * drive) >> 12);

        const int32_t gatedAmp = gateEnv > hitEnv ? gateEnv : hitEnv;
        const int32_t amp = wheelActive ? wheelEnv : (switchPosition == Switch::Middle ? gatedAmp : 4095);
        tone = (tone * amp) >> 12;
        tone = (tone + lastTone) >> 1;
        lastTone = tone;

        const int32_t delayBase = 760 + ((yPlay * yPlay) >> 10);
        // A few samples of wow, with fractional interpolation and a slewed
        // read position so moving Y bends pitch rather than jumping taps.
        const int32_t delayModQ12 = wobble * (2 + (yPlay >> 10)) * 2;
        const int32_t targetQ12 = clampInt(delayBase * 4096 + delayModQ12,
            420 * 4096, (kEchoSize - 2) * 4096);
        const int32_t delayed = readEcho(targetQ12);
        const int32_t feedback = colourEcho(delayed);

        noise = (noise * 1664525u) + 1013904223u;
        const int32_t clockHash = ((int32_t)(noise >> 22) - 512) * (yPlay >> 9);
        const int32_t clockDirt = switchPosition == Switch::Middle ? ((clockHash * amp) >> 12) : clockHash;
        int32_t repeats = wheelActive ? 3000 + (yPlay >> 3) : 820 + ((yPlay * 7) >> 3);
        // Keep the original lower range; use the raw top quarter of Y to
        // reach 1.125 feedback in both normal and Wheel Up modes (Q12).
        if(yKnob > 3072)
        {
            repeats += ((4608 - repeats) * (yKnob - 3072)) / 1023;
        }
        const int32_t echoIn = saturateDelay(tone
            + ((feedback * repeats) / 4096) + (clockDirt / 32));

        echo[echoWrite] = (int16_t)echoIn;
        echoWrite = (echoWrite + 1) & (kEchoSize - 1);

        const int32_t wet = wheelActive ? clampInt(1800 + (yPlay >> 1), 0, 3600) : clampInt(800 + ((yPlay * 3) >> 2), 0, 3400);
        const int32_t mixed = saturateDelay(((tone * (4095 - wet)) + (feedback * wet)) / 4096);
        const int32_t out2 = saturateDelay(tone + ((feedback * (1400 + (yPlay >> 2))) / 4096));

        AudioOut1(mixed);
        AudioOut2(out2);
        CVOut1(clamp12(lfo));
        CVOut2(clamp12((gateEnv - 2048) + (hitEnv >> 2)));

        pulseTimer1 = gateEnv > 160 ? kPulseLength : pulseTimer1 - 1;
        pulseTimer2 = hitEnv > 120 ? kPulseLength : pulseTimer2 - 1;
        PulseOut1(pulseTimer1 > 0);
        PulseOut2(pulseTimer2 > 0);

        LedBrightness(0, amp);
        LedBrightness(1, mainControl);
        LedBrightness(2, xKnob);
        LedBrightness(3, yKnob);
        LedBrightness(4, clampInt(lfo + 2048, 0, 4095));
        LedBrightness(5, wheelActive ? wheelEnv : ((hitEnv > 0) ? hitEnv : clampInt(smearFilter + 2048, 0, 4095)));
    }

private:
    int32_t colourEcho(int32_t delayed)
    {
        // Keep the main low-pass around 5.5 kHz even at maximum Y. Blend
        // only a little smear, instead of putting two dark filters in series.
        delayFilter += (delayed - delayFilter) / 2;
        smearFilter += (delayFilter - smearFilter) / 4;
        return blockFeedbackDc(delayFilter + (smearFilter - delayFilter) / 4);
    }

    int32_t readEcho(int32_t targetQ12)
    {
        // About 85 ms smoothing, capped at 0.25 sample per sample. The cap
        // keeps the read head moving forward even during large time sweeps.
        delayTimeQ12 += clampInt((targetQ12 - delayTimeQ12) / 4096, -1024, 1024);
        const int32_t whole = delayTimeQ12 >> 12;
        const int32_t fraction = delayTimeQ12 & 4095;
        const int32_t newer = echo[(echoWrite - whole) & (kEchoSize - 1)];
        const int32_t older = echo[(echoWrite - whole - 1) & (kEchoSize - 1)];
        return (newer * (4096 - fraction) + older * fraction) / 4096;
    }

    int32_t blockFeedbackDc(int32_t value)
    {
        // Remove DC and low-end buildup (~120 Hz corner at 48 kHz).
        // Fractional state prevents a whole-sample rounding dead band.
        feedbackDcQ12 += (value * 4096 - feedbackDcQ12) / 64;
        return value - (feedbackDcQ12 / 4096);
    }

    static int32_t saturateDelay(int32_t value)
    {
        // Unity gain up to the knee, then smoothly compress towards the
        // rails. Symmetric arithmetic avoids introducing a DC bias.
        const int32_t magnitude = value < 0 ? -value : value;
        if(magnitude <= 1024)
        {
            return value;
        }
        const int32_t excess = magnitude - 1024;
        const int32_t compressed = 1024 + (1023 * excess) / (1023 + excess);
        return value < 0 ? -compressed : compressed;
    }

    static int32_t clampInt(int32_t value, int32_t lo, int32_t hi)
    {
        if(value < lo)
        {
            return lo;
        }

        if(value > hi)
        {
            return hi;
        }

        return value;
    }

    static int32_t clamp12(int32_t value)
    {
        return clampInt(value, kMinAudio, kMaxAudio);
    }

    static int32_t tameUpperTravel(int32_t value)
    {
        if(value <= 3072)
        {
            return value;
        }

        return 3072 + ((value - 3072) >> 2);
    }

    static int32_t triangle(uint32_t phase)
    {
        int32_t value = (int32_t)((phase >> 20) & 4095);

        if(value >= 2048)
        {
            value = 4095 - value;
        }

        return (value << 1) - 2048;
    }

    static int32_t softClip(int32_t value)
    {
        if(value > 2300)
        {
            return kMaxAudio;
        }

        if(value < -2300)
        {
            return kMinAudio;
        }

        return clamp12(value);
    }
};

DubWarning card;

int main()
{
    set_sys_clock_khz(144000, true);
    card.EnableNormalisationProbe();
    card.Run();
}
