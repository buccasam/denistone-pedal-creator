#include "effects/lowshaper/LowShaper.h"

#include <cmath>

#include "lib/dsp/FastDb.h"

namespace {

const char *const kOffOn[] = {"off", "on"};

enum { kBelow, kThreshold, kCompress, kLowGain, kEnhance, kEfreq, kSolo, kOutput };
const ParamDesc kParams[] = {
    {"below",     "Compress below", 60.0f,  250.0f, 120.0f, "Hz", Curve::Log},
    {"threshold", "Threshold",      -60.0f, 0.0f,   -20.0f, "dB", Curve::Linear},
    {"compress",  "Compressor",     0.0f,   1.0f,   1.0f,   "",   Curve::Stepped, kOffOn},
    {"lowgain",   "Low gain",       -12.0f, 24.0f,  0.0f,   "dB", Curve::Linear},
    {"enhance",   "Enhance",        0.0f,   100.0f, 0.0f,   "%",  Curve::Linear},
    {"efreq",     "Enhance freq",   40.0f,  200.0f, 100.0f, "Hz", Curve::Log},
    {"solo",      "Solo low",       0.0f,   1.0f,   0.0f,   "",   Curve::Stepped, kOffOn},
    {"output",    "Output",         -24.0f, 12.0f,  0.0f,   "dB", Curve::Linear},
};

// The fitted numbers (denistone-plugin-match, models/low_control.json)
constexpr float kDcHz = 2.0f;
constexpr float kLowOffsetDb = -0.174f;     // The low band's level at lowgain 0
constexpr float kDetAttackMs = 0.497f;      // Detector: half-wave, |x|, about instant
constexpr float kDetReleaseMs = 0.415f;
constexpr float kGainDownMs = 13.765f;      // The gain in dB, smoothed
constexpr float kGainUpMs = 19.436f;
constexpr float kThresholdOffsetDb = -0.369f;
constexpr float kRatio = 2.992f;            // Inner ratio: a sine sees about 1.55, as half of each cycle has none
constexpr float kKneeDb = 5.936f;

// Enhance: analog prototypes at 100 Hz whose numbers move with L = ln(efreq / 100) as r0 + r1 L + r2 L^2.
// Band (the clean boost): low-pass pole pair (ln w, ln Q), band-pass pole pair (ln w, ln Q), ln gain.
// Dist (what the clipping adds): low-pass pole pair (ln w, ln Q), ln drive, band-pass pole pair (ln w, ln Q), ln gain.
constexpr float kBand[3][5] = {{-0.014721f, -0.29836f, 2.05827f, -1.58509f, 6.70102f}, {1.06769f, -0.07803f, -0.113631f, 1.01767f, -1.23477f}, {0.059391f, -0.003974f, 0.002249f, -0.08215f, -0.028207f}};
constexpr float kDist[3][6] = {{0.029964f, -0.343969f, 2.51072f, 1.51337f, -1.12608f, 5.62391f}, {1.13776f, -0.108367f, -0.008331f, 0.032978f, 0.776819f, -0.946227f}, {0.075933f, -0.008629f, 0.001168f, 0.299238f, -0.367184f, 0.56271f}};

float Coef(float ms, float sampleRate)
{
    return expf(-1000.0f / (ms * sampleRate));
}

// tanh to within 1e-4, clamped past where it's 1 in float (a Pade approximant)
inline float Tanh(float x)
{
    if (x > 4.97f) return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) /
           (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}

// The compressor's static curve: gain in dB for a level in dB (soft knee)
inline float Curve_(float level, float thr)
{
    constexpr float kSlope = 1.0f / kRatio - 1.0f;
    const float over = level - thr;
    if (2.0f * fabsf(over) <= kKneeDb) {
        const float a = over + 0.5f * kKneeDb;
        return kSlope * a * a / (2.0f * kKneeDb);
    }
    return over > 0.0f ? kSlope * over : 0.0f;
}

}  // namespace

const ParamDesc *LowShaper::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void LowShaper::Init(float sampleRate)
{
    sampleRate_ = sampleRate;
    // First-order Butterworth high-pass by the bilinear transform
    const float k = tanf(3.14159265f * kDcHz / sampleRate);
    dcB_ = 1.0f / (1.0f + k);
    dcA_ = (1.0f - k) / (1.0f + k);
    dcX_ = dcY_ = 0.0f;
    for (int i = 0; i < 2; i++) {
        lp_[i].Reset();
        hp_[i].Reset();
    }
    below_ = efreq_ = -1.0f;
    detAttack_ = Coef(kDetAttackMs, sampleRate);
    detRelease_ = Coef(kDetReleaseMs, sampleRate);
    gainDown_ = Coef(kGainDownMs, sampleRate);
    gainUp_ = Coef(kGainUpMs, sampleRate);
    env_ = gainDb_ = 0.0f;
    bandPre_ = bandPost_ = distPre_ = distPost_ = Section();
    primed_ = false;
}

namespace {

// The prototype is at 100 Hz: s -> s / wc, prewarped there; then s = K (1 - 1/z) / (1 + 1/z). Sets a section's
// poles from the pair (w, q) and returns a0, to scale the numerator by.
template <class S>
float Poles(S &s, float w, float q, float K, float wc)
{
    const float W = w * wc, a = K * W / q, W2 = W * W, K2 = K * K;
    const float a0 = K2 + a + W2;
    s.a1 = 2.0f * (W2 - K2) / a0;
    s.a2 = (K2 - a + W2) / a0;
    return a0;
}

// A low-pass pole pair, unity at DC
template <class S>
void LowPass(S &s, float lnW, float lnQ, float K, float wc)
{
    const float w = expf(lnW), W = w * wc;
    const float a0 = Poles(s, w, expf(lnQ), K, wc);
    s.b0 = s.b2 = W * W / a0;
    s.b1 = 2.0f * s.b0;
}

// A pole pair and a zero at DC, with a gain: k wc s / (s^2 + W s / Q + W^2)
template <class S>
void BandPass(S &s, float lnW, float lnQ, float lnK, float K, float wc)
{
    const float a0 = Poles(s, expf(lnW), expf(lnQ), K, wc);
    const float b = expf(lnK) * wc * K / a0;
    s.b0 = b;
    s.b1 = 0.0f;
    s.b2 = -b;
}

}  // namespace

void LowShaper::SetEnhance(float efreq)
{
    const float L = logf(efreq / 100.0f);
    float b[5], d[6];
    for (int i = 0; i < 5; i++) b[i] = kBand[0][i] + (kBand[1][i] + kBand[2][i] * L) * L;
    for (int i = 0; i < 6; i++) d[i] = kDist[0][i] + (kDist[1][i] + kDist[2][i] * L) * L;

    const float K = 2.0f * sampleRate_;
    const float wc = K * tanf(3.14159265f * 100.0f / sampleRate_);
    LowPass(bandPre_, b[0], b[1], K, wc);
    BandPass(bandPost_, b[2], b[3], b[4], K, wc);
    LowPass(distPre_, d[0], d[1], K, wc);
    BandPass(distPost_, d[3], d[4], d[5], K, wc);
    drive_ = expf(d[2]);
    invDrive_ = 1.0f / drive_;
}

void LowShaper::Update(const float *p, const Context &)
{
    if (p[kBelow] != below_) {
        below_ = p[kBelow];
        for (int i = 0; i < 2; i++) {
            lp_[i].Set(FilterType::Lowpass, below_, 0.70710678f, sampleRate_);
            hp_[i].Set(FilterType::Highpass, below_, 0.70710678f, sampleRate_);
        }
    }
    if (p[kEfreq] != efreq_) {
        efreq_ = p[kEfreq];
        SetEnhance(efreq_);
    }
    threshold_ = p[kThreshold] + kThresholdOffsetDb;
    compress_ = p[kCompress] >= 0.5f;
    solo_ = p[kSolo] >= 0.5f;
    enhance_ = p[kEnhance] * 0.01f;
    lowGain_ = lowDb_(p[kLowGain] + kLowOffsetDb);
    out_ = outDb_(p[kOutput]);
    if (!primed_) {
        enhanceNow_ = enhance_;
        lowGainNow_ = lowGain_;
        outNow_ = out_;
        primed_ = true;
    }
}

void LowShaper::Process(float *buf, size_t frames)
{
    // Ramp the levels across the block so knob moves don't zipper
    const float inv = 1.0f / (float) frames;
    const float enhStep = (enhance_ - enhanceNow_) * inv;
    const float lowStep = (lowGain_ - lowGainNow_) * inv;
    const float outStep = (out_ - outNow_) * inv;
    float enh = enhanceNow_, lowGain = lowGainNow_, out = outNow_;
    const bool enhOn = enhance_ > 0.0f || enhanceNow_ > 0.0f;

    float x1 = dcX_, y1 = dcY_, env = env_, gd = gainDb_;
    for (size_t i = 0; i < frames; i++) {
        enh += enhStep;
        lowGain += lowStep;
        out += outStep;

        const float in = buf[i];
        const float x = dcB_ * (in - x1) + dcA_ * y1;  // DC blocker
        x1 = in;
        y1 = x;

        const float low = lp_[1].Process(lp_[0].Process(x));
        const float high = hp_[1].Process(hp_[0].Process(x));

        float g = 1.0f;
        if (compress_) {
            const float v = low > 0.0f ? low : 0.0f;  // Half-wave
            const float c = v > env ? detAttack_ : detRelease_;
            env = c * env + (1.0f - c) * v;
            const float t = Curve_(FastToDb(env + 1e-20f), threshold_);
            const float cg = t < gd ? gainDown_ : gainUp_;
            gd = cg * gd + (1.0f - cg) * t;
            g = FastFromDb(gd);
        }

        float y = low * g * lowGain;
        if (!solo_) y += high;
        if (enhOn) {
            const float v = distPre_.Process(low);
            const float dist = Tanh(drive_ * v) * invDrive_ - v;
            y += enh * (bandPost_.Process(bandPre_.Process(low)) + distPost_.Process(dist));
        }
        buf[i] = y * out;
    }
    dcX_ = x1;
    dcY_ = y1;
    env_ = env;
    gainDb_ = gd;
    enhanceNow_ = enhance_;
    lowGainNow_ = lowGain_;
    outNow_ = out_;
    if (!enhOn) {
        bandPre_.z1 = bandPre_.z2 = bandPost_.z1 = bandPost_.z2 = 0.0f;
        distPre_.z1 = distPre_.z2 = distPost_.z1 = distPost_.z2 = 0.0f;
    }
}
