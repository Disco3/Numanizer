#pragma once

#include "pitch_tracker.h"

namespace numanizer
{
constexpr float kSampleRate = 48000.0f;
enum class Voice { Riff, Bass, Strings };

struct Panel
{
    float tone = 0.45f;
    float resonance = 0.25f;
    float spread = 0.30f;
    float glide = 0.0f;
    float mix = 1.0f;
    float level = 0.5f;
};

struct Stereo { float left, right; };

class Filter
{
  public:
    void Tune(float frequency, float q);
    float Tick(float input);
    float Band() const { return band_; }
    void Clear();

  private:
    float a1_ = 1.0f, a2_ = 0.0f, a3_ = 0.0f;
    float state1_ = 0.0f, state2_ = 0.0f, band_ = 0.0f;
};

class Ensemble
{
  public:
    void Init();
    void Clear();
    void Tune(const Panel& panel);
    Stereo Tick(float input, float envelope, bool gate_open);

  private:
    static constexpr int kRing = 2048;
    float Tap(float delay) const;
    float Sine(float phase) const;
    float delay_[kRing] = {};
    float sine_[257] = {};
    float phase_[3] = {0.00f, 0.33f, 0.67f};
    int head_ = 0, valid_ = 0;
    float spread_ = 0.0f, formant_ = 0.0f;
    float swell_ = 0.0f, attack_ = 0.0f;
    Filter colour_, vowel_low_, vowel_high_;
};

class Pedal
{
  public:
    Pedal();
    void Init();
    // Called once per 48-sample audio block, including while bypassed.
    void SetControls(Voice voice, bool engaged, const Panel& panel);
    Stereo Process(float left, float right);

  private:
    float MonoVoice(float input);
    float previous_input_ = 0.0f, dc_blocked_ = 0.0f;
    float envelope_ = 0.0f, slow_envelope_ = 0.0f, filter_envelope_ = 0.0f;
    float amp_ = 0.0f, pitch_ = 110.0f;
    float phase_a_ = 0.0f, phase_b_ = 0.27f, phase_sub_ = 0.52f;
    float ratio_ = 1.0f, glide_coeff_ = 1.0f;
    float fade_ = 0.0f, fade_target_ = 0.0f;
    int pick_holdoff_ = 0;
    bool gate_ = false, was_locked_ = false;
    Voice voice_ = Voice::Riff;
    Panel panel_;
    PitchTracker tracker_;
    Filter lowpass_a_, lowpass_b_;
    Ensemble ensemble_;
};
} // namespace numanizer
