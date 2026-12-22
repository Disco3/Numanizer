#include "numanizer.h"

#include <algorithm>
#include <cmath>

namespace numanizer
{
namespace
{
constexpr float kPi = 3.14159265359f;
constexpr float kFadeStep = 1.0f / 288.0f; // 6 ms at 48 kHz

float SecondsToCoefficient(float seconds)
{
    return 1.0f - std::exp(-1.0f / (kSampleRate * seconds));
}

// Polynomial correction at a waveform discontinuity to reduce aliasing.
float PolyBlep(float phase, float step)
{
    if(phase < step)
    {
        const float x = phase / step;
        return x + x - x * x - 1.0f;
    }
    if(phase > 1.0f - step)
    {
        const float x = (phase - 1.0f) / step;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

float Pulse(float phase, float step, float width)
{
    float falling = phase - width;
    if(falling < 0.0f)
        falling += 1.0f;
    const float raw = (phase < width ? 1.0f : -1.0f) - (2.0f * width - 1.0f);
    return raw + PolyBlep(phase, step) - PolyBlep(falling, step);
}

void Advance(float& phase, float step)
{
    phase += step;
    if(phase >= 1.0f)
        phase -= 1.0f;
}

float Limit(float x)
{
    const float excess = std::fabs(x) - 0.8f;
    if(excess <= 0.0f)
        return x;
    return std::copysign(0.8f + excess / (1.0f + 5.0f * excess), x);
}
} // namespace

void Filter::Tune(float frequency, float q)
{
    // Topology-preserving state-variable low-pass and band-pass.
    const float g = std::tan(kPi * frequency / kSampleRate);
    a1_ = 1.0f / (1.0f + g * (g + 1.0f / q));
    a2_ = g * a1_;
    a3_ = g * a2_;
}

void Filter::Clear()
{
    state1_ = state2_ = band_ = 0.0f;
}

float Filter::Tick(float input)
{
    const float delta = input - state2_;
    band_ = a1_ * state1_ + a2_ * delta;
    const float low = state2_ + a2_ * state1_ + a3_ * delta;
    state1_ = 2.0f * band_ - state1_;
    state2_ = 2.0f * low - state2_;
    return low;
}

void Ensemble::Init()
{
    for(int i = 0; i <= 256; ++i)
        sine_[i] = std::sin(2.0f * kPi * i / 256.0f);
    vowel_low_.Tune(710.0f, 1.20f);
    vowel_high_.Tune(1190.0f, 1.40f);
}

void Ensemble::Clear()
{
    valid_ = 0;
    swell_ = 0.0f;
    colour_.Clear();
    vowel_low_.Clear();
    vowel_high_.Clear();
}

void Ensemble::Tune(const Panel& panel)
{
    colour_.Tune(870.0f * std::exp2(2.65f * panel.tone), 0.76f);
    formant_ = panel.resonance;
    spread_ = panel.spread;
    attack_ = SecondsToCoefficient(0.003f + 0.42f * panel.glide * panel.glide);
}

float Ensemble::Sine(float phase) const
{
    const float index = phase * 256.0f;
    const int i = static_cast<int>(index);
    return sine_[i] + (index - i) * (sine_[i + 1] - sine_[i]);
}

float Ensemble::Tap(float delay) const
{
    const int n = static_cast<int>(delay);
    if(valid_ < n + 2)
        return 0.0f;
    const int index = (head_ - n + kRing) & (kRing - 1);
    const float current = delay_[index];
    const float prior = delay_[(index + kRing - 1) & (kRing - 1)];
    return current + (delay - n) * (prior - current);
}

Stereo Ensemble::Tick(float input, float envelope, bool gate_open)
{
    const float gate = gate_open ? 1.0f : 0.0f;
    swell_ += (gate - swell_) * (gate_open ? attack_ : 0.00035f);
    const float clean = colour_.Tick(input);
    vowel_low_.Tick(clean);
    vowel_high_.Tick(clean);
    const float voiced = clean + formant_ * (0.82f * vowel_low_.Band() + 0.52f * vowel_high_.Band());
    const float gain = std::min(3.0f, 0.85f / std::sqrt(0.045f + envelope));
    const float body = voiced * gain * swell_;
    delay_[head_] = body;
    if(valid_ < kRing)
        ++valid_;
    constexpr float base[3] = {565.0f, 818.0f, 1075.0f};
    constexpr float depth[3] = {79.0f, 107.0f, 121.0f};
    constexpr float rate[3] = {0.57f, 0.79f, 0.93f};
    float taps[3];
    for(int i = 0; i < 3; ++i)
    {
        taps[i] = Tap(base[i] + depth[i] * spread_ * Sine(phase_[i]));
        Advance(phase_[i], rate[i] / kSampleRate);
    }
    head_ = (head_ + 1) & (kRing - 1);
    const float chorus = 0.64f * spread_;
    const float direct = (1.0f - chorus) * body;
    return {direct + chorus * (0.64f * taps[0] + 0.36f * taps[2]),
            direct + chorus * (0.64f * taps[1] + 0.36f * taps[2])};
}

// Keep the global delay and analysis buffers in BSS on the Seed's internal
// flash build. Only the small nonzero initial values need storage in flash.
Pedal::Pedal() = default;

void Pedal::Init()
{
    ensemble_.Init();
    SetControls(Voice::Riff, false, Panel{});
}

void Pedal::SetControls(Voice requested, bool engaged, const Panel& panel)
{
    // Fade through dry when changing the synthesis algorithm.
    if(requested != voice_ && fade_ == 0.0f)
    {
        voice_ = requested;
        amp_ = 0.0f;
        was_locked_ = false;
        tracker_.Reset();
        lowpass_a_.Clear();
        lowpass_b_.Clear();
        ensemble_.Clear();
    }
    fade_target_ = engaged && requested == voice_ ? 1.0f : 0.0f;
    panel_ = panel;
    if(voice_ == Voice::Strings)
    {
        ensemble_.Tune(panel);
        return;
    }
    const bool bass = voice_ == Voice::Bass;
    const float base = (bass ? 145.0f : 245.0f) * std::exp2(4.1f * panel.tone);
    const float cutoff = std::min(8500.0f, (base + 0.28f * pitch_)
                                           * (1.0f + 1.15f * filter_envelope_));
    lowpass_a_.Tune(cutoff, 0.69f + 1.75f * panel.resonance);
    lowpass_b_.Tune(cutoff, 0.79f);
    // Each oscillator moves up to nine cents either side of the played note.
    ratio_ = std::exp2(9.0f * panel.spread / 1200.0f);
    glide_coeff_ = SecondsToCoefficient(0.0009f + 0.18f * panel.glide * panel.glide);
}

float Pedal::MonoVoice(float input)
{
    tracker_.Push(input, gate_);
    const bool locked = gate_ && tracker_.Locked();
    if(locked)
    {
        const float target = tracker_.Frequency();
        if(!was_locked_)
            pitch_ = target;
        else
            pitch_ += glide_coeff_ * (target - pitch_);
    }
    was_locked_ = locked;
    const float target_amp = locked ? std::min(0.78f, 1.10f * std::sqrt(envelope_)) : 0.0f;
    amp_ += (target_amp - amp_) * (target_amp > amp_ ? 0.0060f : 0.0015f);

    const bool bass = voice_ == Voice::Bass;
    const float step = pitch_ * (bass ? 0.5f : 1.0f) / kSampleRate;
    const float step_a = step / ratio_;
    const float step_b = step * ratio_;
    const float aux_step = bass ? step * 2.0f : step * 0.5f;
    const float a = bass ? (2.0f * phase_a_ - 1.0f - PolyBlep(phase_a_, step_a))
                         : Pulse(phase_a_, step_a, 0.50f);
    const float b = Pulse(phase_b_, step_b, bass ? 0.50f : 0.43f);
    const float aux = Pulse(phase_sub_, aux_step, 0.50f);
    Advance(phase_a_, step_a);
    Advance(phase_b_, step_b);
    Advance(phase_sub_, aux_step);
    const float wave = 0.61f * a + 0.30f * b + 0.09f * aux;
    const float driven = 1.25f * wave / (1.0f + 0.30f * std::fabs(wave));
    const float voice_gain = bass ? 0.55f : 0.44f;
    return voice_gain * amp_ * lowpass_b_.Tick(lowpass_a_.Tick(driven));
}

Stereo Pedal::Process(float left, float right)
{
    // Remove DC on the wet path, then follow pick strength with hysteresis.
    dc_blocked_ = left - previous_input_ + 0.9967f * dc_blocked_;
    previous_input_ = left;
    const float magnitude = std::fabs(dc_blocked_);
    envelope_ += (magnitude - envelope_) * (magnitude > envelope_ ? 0.010f : 0.0013f);
    slow_envelope_ += 0.00048f * (envelope_ - slow_envelope_);
    const bool was_open = gate_;
    gate_ = envelope_ > (gate_ ? 0.0018f : 0.0038f);
    if(pick_holdoff_ > 0)
        --pick_holdoff_;
    if(gate_ && (!was_open || (pick_holdoff_ == 0 && envelope_ > 1.55f * slow_envelope_ + 0.003f)))
    {
        filter_envelope_ = 1.0f;
        pick_holdoff_ = 2400;
    }
    filter_envelope_ *= 0.99986f;

    Stereo wet;
    if(voice_ == Voice::Strings)
        wet = ensemble_.Tick(dc_blocked_, envelope_, gate_);
    else
    {
        const float mono = MonoVoice(dc_blocked_);
        wet = {mono, mono};
    }
    if(fade_ < fade_target_)
        fade_ = std::min(fade_target_, fade_ + kFadeStep);
    else if(fade_ > fade_target_)
        fade_ = std::max(fade_target_, fade_ - kFadeStep);
    if(fade_ == 0.0f)
        return {left, right};

    const float level = 2.0f * panel_.level;
    const float dry = (1.0f - panel_.mix) * left;
    const float l = Limit(level * (dry + panel_.mix * wet.left));
    const float r = Limit(level * (dry + panel_.mix * wet.right));
    return {left + fade_ * (l - left), right + fade_ * (r - right)};
}
} // namespace numanizer
