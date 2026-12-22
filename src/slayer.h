
#pragma once

namespace slayer
{

constexpr float kSampleRate = 48000.0f;
constexpr int kOversampling = 4;

enum class Voice
{
    Rhythm,
    Classic,
    Lead
};

struct Panel
{
    float gain     = 0.65f;
    float bass     = 0.50f;
    float mid      = 0.65f;
    float treble   = 0.55f;
    float presence = 0.50f;
    float level    = 0.50f;
};

class Biquad
{
  public:
    void LowPass(float frequency, float q, float sample_rate);
    void HighPass(float frequency, float q, float sample_rate);
    void Peak(float frequency, float q, float gain_db,
              float sample_rate);
    void LowShelf(float frequency, float gain_db,
                  float sample_rate);
    void HighShelf(float frequency, float gain_db,
                   float sample_rate);

    float Process(float input);
    void Reset();

  private:
    void SetCoefficients(float b0, float b1, float b2,
                         float a0, float a1, float a2);

    float b0_ = 1.0f;
    float b1_ = 0.0f;
    float b2_ = 0.0f;
    float a1_ = 0.0f;
    float a2_ = 0.0f;

    float z1_ = 0.0f;
    float z2_ = 0.0f;
};

class Slayer
{
  public:
    void Init();
    void Reset();
    void SetControls(Voice voice, const Panel& panel);
    float Process(float input);

  private:
    float Distort(float input);
    float NoiseGate(float input);

    Voice voice_ = Voice::Classic;
    Panel panel_;

    Biquad input_highpass_;
    Biquad pre_emphasis_;
    Biquad interstage_;
    Biquad anti_alias_[4];

    Biquad bass_eq_;
    Biquad mid_eq_;
    Biquad treble_eq_;
    Biquad presence_eq_;
    Biquad output_lowpass_;

    float previous_input_ = 0.0f;
    float envelope_ = 0.0f;
    float gate_gain_ = 0.0f;

    float drive_ = 1.0f;
    float second_drive_ = 1.0f;
    float gate_threshold_ = 0.002f;
    float output_gain_ = 1.0f;
};

} // namespace slayer
