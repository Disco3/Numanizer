
#include "slayer.h"

#include <algorithm>
#include <cmath>

namespace slayer
{

namespace
{

constexpr float kPi = 3.14159265359f;
constexpr float kOversampledRate = kSampleRate * kOversampling;

float Clamp(float value, float minimum, float maximum)
{
    return std::max(minimum, std::min(maximum, value));
}

float SoftClip(float x)
{
    return x / (1.0f + std::fabs(x));
}

float TubeClip(float x)
{
    x = Clamp(x, -1.5f, 1.5f);
    return x - (4.0f / 27.0f) * x * x * x;
}

} // namespace


// ============================================================
// Biquad filters
// ============================================================

void Biquad::SetCoefficients(float b0, float b1, float b2,
                             float a0, float a1, float a2)
{
    b0_ = b0 / a0;
    b1_ = b1 / a0;
    b2_ = b2 / a0;
    a1_ = a1 / a0;
    a2_ = a2 / a0;
}

void Biquad::Reset()
{
    z1_ = 0.0f;
    z2_ = 0.0f;
}

float Biquad::Process(float input)
{
    const float output = b0_ * input + z1_;

    z1_ = b1_ * input - a1_ * output + z2_;
    z2_ = b2_ * input - a2_ * output;

    return output;
}

void Biquad::LowPass(float frequency, float q,
                     float sample_rate)
{
    const float w = 2.0f * kPi * frequency / sample_rate;
    const float c = std::cos(w);
    const float a = std::sin(w) / (2.0f * q);

    SetCoefficients(
        (1.0f - c) * 0.5f,
        1.0f - c,
        (1.0f - c) * 0.5f,
        1.0f + a,
        -2.0f * c,
        1.0f - a);
}

void Biquad::HighPass(float frequency, float q,
                      float sample_rate)
{
    const float w = 2.0f * kPi * frequency / sample_rate;
    const float c = std::cos(w);
    const float a = std::sin(w) / (2.0f * q);

    SetCoefficients(
        (1.0f + c) * 0.5f,
        -(1.0f + c),
        (1.0f + c) * 0.5f,
        1.0f + a,
        -2.0f * c,
        1.0f - a);
}

void Biquad::Peak(float frequency, float q,
                  float gain_db, float sample_rate)
{
    const float A = std::pow(10.0f, gain_db / 40.0f);
    const float w = 2.0f * kPi * frequency / sample_rate;
    const float c = std::cos(w);
    const float a = std::sin(w) / (2.0f * q);

    SetCoefficients(
        1.0f + a * A,
        -2.0f * c,
        1.0f - a * A,
        1.0f + a / A,
        -2.0f * c,
        1.0f - a / A);
}

void Biquad::LowShelf(float frequency, float gain_db,
                      float sample_rate)
{
    const float A = std::pow(10.0f, gain_db / 40.0f);
    const float w = 2.0f * kPi * frequency / sample_rate;
    const float c = std::cos(w);
    const float beta = std::sqrt(2.0f * A) * std::sin(w);

    SetCoefficients(
        A * ((A + 1.0f) - (A - 1.0f) * c + beta),
        2.0f * A * ((A - 1.0f) - (A + 1.0f) * c),
        A * ((A + 1.0f) - (A - 1.0f) * c - beta),
        (A + 1.0f) + (A - 1.0f) * c + beta,
        -2.0f * ((A - 1.0f) + (A + 1.0f) * c),
        (A + 1.0f) + (A - 1.0f) * c - beta);
}

void Biquad::HighShelf(float frequency, float gain_db,
                       float sample_rate)
{
    const float A = std::pow(10.0f, gain_db / 40.0f);
    const float w = 2.0f * kPi * frequency / sample_rate;
    const float c = std::cos(w);
    const float beta = std::sqrt(2.0f * A) * std::sin(w);

    SetCoefficients(
        A * ((A + 1.0f) + (A - 1.0f) * c + beta),
        -2.0f * A * ((A - 1.0f) + (A + 1.0f) * c),
        A * ((A + 1.0f) + (A - 1.0f) * c - beta),
        (A + 1.0f) - (A - 1.0f) * c + beta,
        2.0f * ((A - 1.0f) - (A + 1.0f) * c),
        (A + 1.0f) - (A - 1.0f) * c - beta);
}


// ============================================================
// Slayer initialization
// ============================================================

void Slayer::Init()
{
    // Eighth-order Butterworth anti-aliasing filter.
    constexpr float q[4] =
    {
        0.509796f,
        0.601345f,
        0.899976f,
        2.562915f
    };

    for(int i = 0; i < 4; ++i)
    {
        anti_alias_[i].LowPass(
            16000.0f, q[i], kOversampledRate);
    }

    SetControls(Voice::Classic, Panel{});
    Reset();
}

void Slayer::Reset()
{
    input_highpass_.Reset();
    pre_emphasis_.Reset();
    interstage_.Reset();

    for(int i = 0; i < 4; ++i)
        anti_alias_[i].Reset();

    bass_eq_.Reset();
    mid_eq_.Reset();
    treble_eq_.Reset();
    presence_eq_.Reset();
    output_lowpass_.Reset();

    previous_input_ = 0.0f;
    envelope_ = 0.0f;
    gate_gain_ = 0.0f;
}


// ============================================================
// Voice and control settings
// ============================================================

void Slayer::SetControls(Voice voice, const Panel& panel)
{
    voice_ = voice;
    panel_ = panel;

    float input_cutoff = 100.0f;
    float emphasis_frequency = 850.0f;
    float emphasis_gain = 5.0f;
    float interstage_cutoff = 6500.0f;
    float mid_frequency = 850.0f;
    float mid_offset = 0.0f;
    float drive_multiplier = 1.0f;

    switch(voice_)
    {
        case Voice::Rhythm:

            input_cutoff = 135.0f;
            emphasis_frequency = 950.0f;
            emphasis_gain = 6.0f;
            interstage_cutoff = 6800.0f;
            mid_frequency = 750.0f;
            mid_offset = -1.5f;
            drive_multiplier = 0.90f;
            break;

        case Voice::Classic:

            input_cutoff = 100.0f;
            emphasis_frequency = 850.0f;
            emphasis_gain = 5.0f;
            interstage_cutoff = 6500.0f;
            mid_frequency = 850.0f;
            mid_offset = 2.0f;
            drive_multiplier = 1.0f;
            break;

        case Voice::Lead:

            input_cutoff = 80.0f;
            emphasis_frequency = 1150.0f;
            emphasis_gain = 7.0f;
            interstage_cutoff = 5800.0f;
            mid_frequency = 1050.0f;
            mid_offset = 4.0f;
            drive_multiplier = 1.25f;
            break;
    }

    const float gain = Clamp(panel.gain, 0.0f, 1.0f);

    drive_ = drive_multiplier *
             (3.0f + 37.0f * gain * gain);

    second_drive_ = 1.2f + 3.5f * gain;

    gate_threshold_ = 0.0015f + 0.0015f * gain;

    output_gain_ = 0.65f * Clamp(panel.level, 0.0f, 1.0f);

    input_highpass_.HighPass(
        input_cutoff, 0.707f, kSampleRate);

    pre_emphasis_.Peak(
        emphasis_frequency, 0.85f,
        emphasis_gain, kSampleRate);

    interstage_.LowPass(
        interstage_cutoff, 0.707f, kOversampledRate);

    // Approximately +/- 9 dB of bass adjustment.
    bass_eq_.LowShelf(
        180.0f,
        18.0f * (panel.bass - 0.5f),
        kSampleRate);

    // Approximately +/- 12 dB of midrange adjustment.
    mid_eq_.Peak(
        mid_frequency, 0.85f,
        24.0f * (panel.mid - 0.5f) + mid_offset,
        kSampleRate);

    treble_eq_.HighShelf(
        2500.0f,
        18.0f * (panel.treble - 0.5f),
        kSampleRate);

    presence_eq_.HighShelf(
        4500.0f,
        12.0f * (panel.presence - 0.5f),
        kSampleRate);

    output_lowpass_.LowPass(
        6500.0f + 3500.0f * panel.presence,
        0.707f, kSampleRate);
}


// ============================================================
// Noise gate
// ============================================================

float Slayer::NoiseGate(float input)
{
    const float magnitude = std::fabs(input);

    const float envelope_coefficient =
        magnitude > envelope_ ? 0.04f : 0.0005f;

    envelope_ +=
        envelope_coefficient * (magnitude - envelope_);

    // A soft transition avoids an abrupt on/off gate.
    const float target = Clamp(
        (envelope_ - gate_threshold_) /
        gate_threshold_,
        0.0f, 1.0f);

    const float gate_coefficient =
        target > gate_gain_ ? 0.12f : 0.0015f;

    gate_gain_ +=
        gate_coefficient * (target - gate_gain_);

    return input * gate_gain_;
}


// ============================================================
// Cascaded distortion stages
// ============================================================

float Slayer::Distort(float input)
{
    // First stage: overdriven preamp.
    float signal = SoftClip(input * drive_);

    // Remove excessive high-frequency content between stages.
    signal = interstage_.Process(signal);

    // Second stage: more aggressive saturation.
    signal = TubeClip(signal * second_drive_);

    return signal;
}


// ============================================================
// Main audio processing
// ============================================================

float Slayer::Process(float input)
{
    float signal = input_highpass_.Process(input);

    signal = NoiseGate(signal);
    signal = pre_emphasis_.Process(signal);

    float processed = 0.0f;

    // Four-times oversampling using linear interpolation.
    for(int i = 0; i < kOversampling; ++i)
    {
        const float fraction =
            static_cast<float>(i + 1) / kOversampling;

        float sample =
            previous_input_ +
            fraction * (signal - previous_input_);

        sample = Distort(sample);

        // Filter before returning to the native sample rate.
        for(int j = 0; j < 4; ++j)
            sample = anti_alias_[j].Process(sample);

        processed = sample;
    }

    previous_input_ = signal;

    // Post-distortion tone stack.
    processed = bass_eq_.Process(processed);
    processed = mid_eq_.Process(processed);
    processed = treble_eq_.Process(processed);
    processed = presence_eq_.Process(processed);

    // Reduce excessive digital fizz.
    processed = output_lowpass_.Process(processed);

    processed *= output_gain_;

    // Protect the output from excessive EQ boost.
    return Clamp(processed, -0.98f, 0.98f);
}

} // namespace slayer
