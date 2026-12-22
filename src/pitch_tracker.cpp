#include "pitch_tracker.h"

#include <algorithm>
#include <cmath>

namespace numanizer
{
namespace
{
// Parabolic interpolation matters on the high strings, where a single
// analysis sample can represent a large fraction of one cycle.
float PeakOffset(const float* score, int lag)
{
    const float curvature = 2.0f * score[lag] - score[lag - 1] - score[lag + 1];
    return curvature > 1.0e-6f ? 0.5f * (score[lag + 1] - score[lag - 1]) / curvature : 0.0f;
}
} // namespace

void PitchTracker::Reset()
{
    count_ = decimation_ = hop_ = misses_ = 0;
    frequency_ = candidate_ = 0.0f;
    for(auto& state : filter_)
        state[0] = state[1] = 0.0f;
}

void PitchTracker::Push(float sample, bool gate_open)
{
    // Two identical 1.55 kHz Butterworth biquads at 48 kHz, transposed DF-II.
    constexpr float b0 = 0.00897717f, b1 = 0.01795434f, b2 = b0;
    constexpr float a1 = -1.71466015f, a2 = 0.75056883f;
    for(auto& state : filter_)
    {
        const float out = b0 * sample + state[0];
        state[0] = b1 * sample - a1 * out + state[1];
        state[1] = b2 * sample - a2 * out;
        sample = out;
    }
    if(++decimation_ < kDecimation)
        return;
    decimation_ = 0;
    if(!gate_open)
    {
        count_ = hop_ = misses_ = 0;
        frequency_ = candidate_ = 0.0f;
        return;
    }
    samples_[head_] = samples_[head_ + kRing] = sample;
    head_ = (head_ + 1) & (kRing - 1);
    if(count_ < kRing)
        ++count_;
    if(++hop_ == kHop)
    {
        hop_ = 0;
        Accept(Estimate());
    }
}

float PitchTracker::Estimate() const
{
    if(count_ < 48)
        return 0.0f;
    const int max_lag = std::min(int(kMaxLag), count_ / 2);
    const int window = std::min(int(kWindow), count_ - max_lag);
    const float* frame = samples_ + head_ + kRing - window;
    float energy = 0.0f;
    for(int i = 0; i < window; ++i)
        energy += frame[i] * frame[i];
    if(energy < window * 2.5e-7f)
        return 0.0f;

    // Normalized square difference in correlation form. Choose the first
    // strong local peak, then refine its lag to retain bends and vibrato.
    float score[kMaxLag + 1] = {};
    float delayed_energy = energy;
    for(int lag = 1; lag <= max_lag; ++lag)
    {
        const float* delayed = frame - lag;
        delayed_energy += delayed[0] * delayed[0] - delayed[window] * delayed[window];
        if(lag < 3)
            continue;
        float dot = 0.0f;
        for(int i = 0; i < window; ++i)
            dot += frame[i] * delayed[i];
        score[lag] = 2.0f * dot / (energy + delayed_energy + 1.0e-12f);
    }
    float peaks[kMaxLag + 1] = {};
    float best = 0.0f;
    for(int lag = 4; lag < max_lag; ++lag)
    {
        if(score[lag] >= score[lag - 1] && score[lag] > score[lag + 1])
        {
            peaks[lag] = score[lag] + 0.25f * (score[lag + 1] - score[lag - 1]) * PeakOffset(score, lag);
            best = std::max(best, peaks[lag]);
        }
    }
    for(int lag = 4; lag < max_lag; ++lag)
    {
        // A half-sample peak on a short period is still underestimated by
        // the parabola. Use a slightly wider tolerance on the highest notes.
        const float threshold = std::max(0.82f, (lag <= 6 ? 0.89f : 0.94f) * best);
        if(peaks[lag] < threshold)
            continue;
        float period = lag + PeakOffset(score, lag);
        // Refine short periods over several cycles when the frame permits.
        // This reduces interpolation bias without quantising the note.
        if(period < 13.0f)
        {
            const int cycles = std::min(5, static_cast<int>((max_lag - 2) / period));
            const int centre = static_cast<int>(period * cycles + 0.5f);
            if(cycles >= 2)
            {
                int peak = centre;
                for(int i = centre - 1; i <= centre + 1; ++i)
                    if(peaks[i] > peaks[peak])
                        peak = i;
                if(peaks[peak] >= 0.82f)
                    period = (peak + PeakOffset(score, peak)) / cycles;
            }
        }
        const float hz = 6000.0f / period;
        if(hz >= 72.0f && hz <= 1360.0f)
            return hz;
    }
    return 0.0f;
}

void PitchTracker::Accept(float estimate)
{
    if(estimate > 0.0f)
    {
        // Require two consistent estimates for a new note or a large jump.
        // Small changes follow continuously without semitone quantisation.
        const bool nearby = Locked() && std::fabs(estimate - frequency_) < 0.055f * frequency_;
        const bool confirmed = candidate_ > 0.0f && std::fabs(estimate - candidate_) < 0.045f * candidate_;
        if(nearby || confirmed)
        {
            frequency_ = estimate;
            candidate_ = estimate;
            misses_ = 0;
            return;
        }
    }
    candidate_ = estimate;
    if(misses_ < 6)
        ++misses_;
    if(misses_ == 6)
        frequency_ = 0.0f;
}
} // namespace numanizer
