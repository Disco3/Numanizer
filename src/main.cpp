
#include "pedal_devkit.h"
#include "numanizer.h"
#include "slayer.h"
#include "dfu_bootloader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "util/scopedirqblocker.h"

namespace
{

daisy::pedal_devkit::Hardware hw;

numanizer::Pedal pedal;
slayer::Slayer distortion;
DfuBootloader dfu;

using numanizer::Voice;

constexpr float kFadeStep = 1.0f / 288.0f;

enum class Mode
{
    Numan,
    Slayer
};

Mode active_mode = Mode::Numan;

slayer::Voice active_slayer_voice =
    slayer::Voice::Classic;

float effect_fade = 0.0f;

struct Diagnostics
{
    uint32_t blocks = 0;
    uint64_t total_ticks = 0;
    uint32_t max_ticks = 0;

    float input_peak = 0.0f;
    float output_peak = 0.0f;
    float input_sum_squares = 0.0f;
    float output_sum_squares = 0.0f;

    uint32_t samples = 0;

    uint32_t full_scale = 0;

    float pots[6] = {};

    Mode mode = Mode::Numan;
    Voice voice = Voice::Riff;

    bool engaged = false;
};

Diagnostics diagnostics;



// ============================================================
// Toggle switch selection
// ============================================================

Voice ToggleVoice()
{
    switch(hw.sw1.Read())
    {
        case daisy::Switch3::POS_LEFT:
            return Voice::Bass;

        case daisy::Switch3::POS_RIGHT:
            return Voice::Strings;

        default:
            return Voice::Riff;
    }
}

slayer::Voice SlayerVoice(Voice voice)
{
    switch(voice)
    {
        case Voice::Bass:
            return slayer::Voice::Rhythm;

        case Voice::Strings:
            return slayer::Voice::Lead;

        default:
            return slayer::Voice::Classic;
    }
}


// ============================================================
// Slayer voice output calibration
// ============================================================

float SlayerOutputTrim(slayer::Voice voice)
{
    switch(voice)
    {
        case slayer::Voice::Rhythm:
            return 0.199526f; // -14 dB

        case slayer::Voice::Classic:
            return 0.158489f; // -16 dB

        case slayer::Voice::Lead:
            return 0.158489f; // -16 dB

        default:
            return 1.0f;
    }
}


float EndStops(float value)
{
    if(value < 0.003f)
        return 0.0f;

    if(value > 0.997f)
        return 1.0f;

    return value;
}

int ToDbfs(float amplitude)
{
    if(amplitude <= 0.000001f)
        return -120;

    return static_cast<int>(
        std::round(20.0f * std::log10(amplitude)));
}



// ============================================================
// Audio callback
// ============================================================

void AudioCallback(daisy::AudioHandle::InputBuffer in,
                   daisy::AudioHandle::OutputBuffer out,
                   size_t size)
{
    const uint32_t start_tick = daisy::System::GetTick();
    hw.UpdateAllControls();

    static bool engaged = false;

    const bool second_down = hw.fsw_2.Pressed();
    dfu.Update(hw.fsw_1.Pressed(), second_down, daisy::System::GetNow());

    if(hw.fsw_1.RisingEdge() && !second_down)
        engaged = !engaged;


    // Debounce three-position voice selector.

    static Voice previous = Voice::Riff;
    static Voice selected = Voice::Riff;
    static unsigned stable = 0;

    const Voice current = ToggleVoice();

    if(current != previous)
    {
        stable = 0;
        previous = current;
    }

    if(stable < 12)
        ++stable;

    if(stable == 12)
        selected = current;


    // SW2 selects the effect family.

    static Mode requested_mode = Mode::Numan;
    static Mode previous_mode = Mode::Numan;
    static unsigned mode_stable = 0;

    const Mode current_mode =
        hw.sw2.Pressed() ? Mode::Slayer : Mode::Numan;

    if(current_mode != previous_mode)
    {
        mode_stable = 0;
        previous_mode = current_mode;
    }

    if(mode_stable < 12)
        ++mode_stable;

    if(mode_stable == 12)
        requested_mode = current_mode;


    const slayer::Voice requested_slayer_voice =
        SlayerVoice(selected);

    bool mode_changed = false;

    // Change effects only after fading to dry.

    if(effect_fade == 0.0f)
    {
        if(active_mode != requested_mode)
        {
            active_mode = requested_mode;
            mode_changed = true;
        }

        if(active_mode == Mode::Slayer &&
           (mode_changed ||
            active_slayer_voice != requested_slayer_voice))
        {
            active_slayer_voice = requested_slayer_voice;

            distortion.Reset();

            mode_changed = true;
        }
    }


    // Read potentiometers.

    float pot[6];

    for(int i = 0; i < 6; ++i)
        pot[i] = EndStops(hw.pot[i].Value());


    // Configure the active DSP engine.

    if(active_mode == Mode::Numan)
    {
        numanizer::Panel panel;

        panel.tone      = pot[0];
        panel.resonance = pot[1];
        panel.spread    = pot[2];
        panel.glide     = pot[3];
        panel.mix       = pot[4];
        panel.level     = pot[5];

        pedal.SetControls(selected, true, panel);
    }
    else
    {
        slayer::Panel panel;

        panel.gain     = pot[0];
        panel.bass     = pot[1];
        panel.mid      = pot[2];
        panel.treble   = pot[3];
        panel.presence = pot[4];
        panel.level    = pot[5];

        // Reduce CPU overhead by updating the filter
        // coefficients approximately every 8 ms.

        static unsigned update_counter = 0;

        if(mode_changed || update_counter == 0)
        {
            distortion.SetControls(
                active_slayer_voice, panel);

            update_counter = 7;
        }
        else
        {
            --update_counter;
        }
    }


    // Determine whether a transition is required.

    const bool transitioning =
        active_mode != requested_mode ||
        (active_mode == Mode::Slayer &&
         active_slayer_voice != requested_slayer_voice);

    const float fade_target =
        engaged && !transitioning ? 1.0f : 0.0f;


    // ========================================================
    // LED indicators
    // ========================================================

    hw.led1.Set(engaged ? 1.0f : 0.0f);

    if(active_mode == Mode::Slayer)
    {
        hw.led2.Set(1.0f, 0.0f, 0.0f);
    }
    else
    {
        if(selected == Voice::Riff)
            hw.led2.Set(0.0f, 1.0f, 0.0f);

        else if(selected == Voice::Bass)
            hw.led2.Set(1.0f, 0.65f, 0.0f);

        else
            hw.led2.Set(0.0f, 0.0f, 1.0f);
    }

    hw.led1.Update();
    hw.led2.Update();


    // ========================================================
    // Process audio
    // ========================================================

    for(size_t i = 0; i < size; ++i)
    {
        const float left  = in[0][i];
        const float right = in[1][i];

        float wet_left;
        float wet_right;

        if(active_mode == Mode::Numan)
        {
            const numanizer::Stereo signal =
                pedal.Process(left, right);

            wet_left  = signal.left;
            wet_right = signal.right;
        }
        
else
{
    const float signal =
        distortion.Process(left)
        * SlayerOutputTrim(active_slayer_voice);

    wet_left  = signal;
    wet_right = signal;
}



        // Smooth bypass and effect transitions.

        if(effect_fade < fade_target)
        {
            effect_fade = std::min(
                fade_target,
                effect_fade + kFadeStep);
        }
        else if(effect_fade > fade_target)
        {
            effect_fade = std::max(
                fade_target,
                effect_fade - kFadeStep);
        }


        // Blend between dry and processed audio.

        out[0][i] =
            left + effect_fade * (wet_left - left);

        out[1][i] =
            right + effect_fade * (wet_right - right);
    }

    // Start a fresh measurement when the mode,
    // voice or bypass state changes.

    if(diagnostics.mode != active_mode ||
       diagnostics.voice != selected ||
       diagnostics.engaged != engaged)
    {
        diagnostics = Diagnostics{};
    }

    diagnostics.mode = active_mode;
    diagnostics.voice = selected;
    diagnostics.engaged = engaged;

    for(int i = 0; i < 6; ++i)
        diagnostics.pots[i] = pot[i];

    
// Measure digital audio peaks and RMS energy.

for(size_t i = 0; i < size; ++i)
{
    const float input = in[0][i];
    const float output = out[0][i];

    diagnostics.input_peak = std::max(
        diagnostics.input_peak,
        std::fabs(input));

    const float peak = std::max(
        std::fabs(out[0][i]),
        std::fabs(out[1][i]));

    diagnostics.output_peak = std::max(
        diagnostics.output_peak, peak);

    diagnostics.input_sum_squares +=
        input * input;

    diagnostics.output_sum_squares +=
        output * output;

    if(peak >= 0.999f)
        ++diagnostics.full_scale;
}

diagnostics.samples +=
    static_cast<uint32_t>(size);


    // Measure elapsed processing time.

    const uint32_t elapsed =
        daisy::System::GetTick() - start_tick;

    diagnostics.total_ticks += elapsed;

    diagnostics.max_ticks = std::max(
        diagnostics.max_ticks, elapsed);

    ++diagnostics.blocks;

}

} // namespace


// ============================================================
// Main initialization
// ============================================================


int main()
{
    hw.Init();

    hw.seed.SetAudioSampleRate(
        daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);

    hw.seed.SetAudioBlockSize(48);

    pedal.Init();
    distortion.Init();

    // Enable USB serial without waiting for a computer.
    hw.seed.StartLog(false);

    hw.seed.StartAudio(AudioCallback);

    const float ticks_per_block =
        daisy::System::GetTickFreq() / 1000.0f;

    uint32_t last_report = daisy::System::GetNow();
    while(true)
    {
        dfu.Service(hw);
        const uint32_t now = daisy::System::GetNow();
        if(now - last_report < 500u)
        {
            daisy::System::Delay(1);
            continue;
        }
        last_report = now;

        Diagnostics report;

        // Briefly protect the snapshot from the audio ISR.
        {
            daisy::ScopedIrqBlocker blocker;
            report = diagnostics;
            diagnostics = Diagnostics{};
        }

        
    if(report.blocks == 0 || report.samples == 0)
    continue;

    const float input_rms = std::sqrt(
        report.input_sum_squares / report.samples);

    const float output_rms = std::sqrt(
        report.output_sum_squares / report.samples);

    const int input_peak_db =
        ToDbfs(report.input_peak);

    const int output_peak_db =
        ToDbfs(report.output_peak);

    const int input_rms_db =
        ToDbfs(input_rms);

    const int output_rms_db =
        ToDbfs(output_rms);


        const float cpu_average =
            100.0f * report.total_ticks /
            (report.blocks * ticks_per_block);

        const float cpu_peak =
            100.0f * report.max_ticks /
            ticks_per_block;

        const char* mode_name =
            report.mode == Mode::Numan
            ? "NUMAN" : "SLAYER";

        const char* voice_name;

        if(report.mode == Mode::Numan)
        {
            voice_name =
                report.voice == Voice::Bass ? "BASS" :
                report.voice == Voice::Strings ? "STRINGS" :
                "RIFF";
        }
        else
        {
            voice_name =
                report.voice == Voice::Bass ? "RHYTHM" :
                report.voice == Voice::Strings ? "LEAD" :
                "CLASSIC";
        }

        hw.seed.PrintLine(
            "%s | %s | %s",
            mode_name,
            voice_name,
            report.engaged ? "ON" : "BYPASS");

        
const unsigned avg10 =
    static_cast<unsigned>(
        cpu_average * 10.0f + 0.5f);

const unsigned peak10 =
    static_cast<unsigned>(
        cpu_peak * 10.0f + 0.5f);

hw.seed.PrintLine(
    "CPU AVG: %u.%u%% | PEAK: %u.%u%%",
    avg10 / 10,
    avg10 % 10,
    peak10 / 10,
    peak10 % 10);


        hw.seed.PrintLine(
            "IN: %u%% | OUT: %u%% | FS: %u",
            static_cast<unsigned>(report.input_peak * 100),
            static_cast<unsigned>(report.output_peak * 100),
            static_cast<unsigned>(report.full_scale));


hw.seed.PrintLine(
    "PEAK dBFS: IN:%d | OUT:%d",
    input_peak_db,
    output_peak_db);

hw.seed.PrintLine(
    "RMS dBFS (L): IN:%d | OUT:%d",
    input_rms_db,
    output_rms_db);


        hw.seed.PrintLine(
            "VR1:%u VR2:%u VR3:%u VR4:%u VR5:%u VR6:%u",
            static_cast<unsigned>(report.pots[0] * 100),
            static_cast<unsigned>(report.pots[1] * 100),
            static_cast<unsigned>(report.pots[2] * 100),
            static_cast<unsigned>(report.pots[3] * 100),
            static_cast<unsigned>(report.pots[4] * 100),
            static_cast<unsigned>(report.pots[5] * 100));

        hw.seed.PrintLine("----------------------------");
    }
}
 
