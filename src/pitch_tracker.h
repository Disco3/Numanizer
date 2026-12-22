#pragma once

namespace numanizer
{
// Fixed at 48 kHz. Two low-pass sections precede the 8:1 decimator.
class PitchTracker
{
  public:
    void Reset();
    void Push(float sample, bool gate_open);
    bool Locked() const { return frequency_ > 0.0f; }
    float Frequency() const { return frequency_; }

  private:
    static constexpr int kRing = 256;
    static constexpr int kDecimation = 8;
    static constexpr int kHop = 24;
    static constexpr int kWindow = 96;
    static constexpr int kMaxLag = 85;
    float Estimate() const;
    void Accept(float estimate);

    // Mirrored ring allows contiguous reads across the wrap.
    float samples_[2 * kRing] = {};
    float filter_[2][2] = {};
    int head_ = 0;
    int count_ = 0;
    int decimation_ = 0;
    int hop_ = 0;
    int misses_ = 0;
    float candidate_ = 0.0f;
    float frequency_ = 0.0f;
};
} // namespace numanizer
