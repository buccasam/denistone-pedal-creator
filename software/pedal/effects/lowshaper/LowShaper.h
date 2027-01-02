// Low Shaper: tightens and fattens the low end of a bass. A compressor on the lows alone, and a saturated bass
// boost added on top.
//
// Name: Low Shaper
// Groups: Dynamics, Drive
//
// A model of a low-end plugin, measured and fitted in denistone-plugin-match (models/low_control.py there). The
// same structure as the plugin, with its numbers fitted to it:
//
//   input  -> DC blocker (2 Hz)
//          -> crossover at `below` (Linkwitz-Riley, 24 dB/oct): low and high bands, which add back to the input
//             with only a phase turn
//   low    -> compressor -> lowgain
//             the compressor hears the low band alone. Its detector is half-wave and instant: the gain only
//             comes down on the positive half of each cycle, and is then smoothed (about 14 ms down, 19 ms up).
//             That bends each cycle a little: the 2nd harmonic that gives it its "tight" sound. On a steady
//             note it reads as about 1.55:1 above the threshold
//   enhance = from the low band (before the compressor), times enhance / 100: a bass boost around `efreq`
//             (low-pass -> band-pass) that clips softly as it gets loud. The clipping's own part (tanh(v) - v
//             of a low-passed copy) has its own band-pass, which gives its harmonics the plugin's phase. Added
//             at the output, so lowgain doesn't change it
//   out    =  (low + high + enhance) x output;  solo: (low + enhance) x output
//
// Against the plugin, over a test signal of sweeps, steps, bursts and bass playing: -34 to -42 dB error for each
// control on its own, -27 to -34 dB for Enhance, median -29.5 dB over 30 random settings.
//
// Parameters:
//   below      60..250 Hz   Where the low band ends
//   threshold  -60..0 dB    Where the compressor starts (the level of a steady low note, RMS)
//   compress   off, on      The compressor (off: the crossover stays in, so the sound barely changes)
//   lowgain    -12..24 dB   The low band's level, after the compressor
//   enhance    0..100 %     How much saturated boost is added (0: none)
//   efreq      40..200 Hz   Where the boost sits
//   solo       off, on      The low band (and the boost) alone
//   output     -24..12 dB
//
// Cost: 8 biquads, a tanh and a compressor per sample: about 8% of the v3.x pedal (6% with enhance at 0),
// estimated on the PC against SoftClip. Filters are worked out again only when their knob moves.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/Biquad.h"
#include "lib/dsp/DbGain.h"

class LowShaper : public Effect {
public:
    using Effect::Effect;

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    // A second-order section with its coefficients set directly (the enhance filters aren't cookbook shapes)
    struct Section {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        float Process(float x)
        {
            float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    void SetEnhance(float efreq);

    float sampleRate_ = 48000.0f;

    // Input DC blocker (first order, 2 Hz)
    float dcB_ = 1.0f, dcA_ = 0.0f, dcX_ = 0.0f, dcY_ = 0.0f;

    // Crossover: two Butterworth sections per band
    Biquad lp_[2], hp_[2];
    float below_ = -1.0f;

    // Compressor
    float detAttack_ = 0.0f, detRelease_ = 0.0f;    // Detector smoothing coefficients
    float gainDown_ = 0.0f, gainUp_ = 0.0f;         // Gain smoothing coefficients (dB domain)
    float env_ = 0.0f, gainDb_ = 0.0f;
    float threshold_ = -20.0f;
    bool  compress_ = true;

    // Enhance
    Section bandPre_, bandPost_;                   // The clean boost
    Section distPre_, distPost_;                   // What the clipping adds
    float efreq_ = -1.0f;
    float drive_ = 1.0f, invDrive_ = 1.0f;
    float enhance_ = 0.0f, enhanceNow_ = 0.0f;      // Amount wanted, and at the end of the last block

    bool  solo_ = false;
    DbGain lowDb_, outDb_;
    float lowGain_ = 1.0f, lowGainNow_ = 1.0f;
    float out_ = 1.0f, outNow_ = 1.0f;
    bool  primed_ = false;
};
