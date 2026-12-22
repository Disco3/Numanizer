
#include "pedal_devkit.h"
#include "numanizer.h"
#include "slayer.h"

#include <algorithm>

namespace
{

daisy::pedal_devkit::Hardware hw;

numanizer::Pedal pedal;
slayer::Slayer distortion;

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

float EndStops(float value)
{
    if(value < 0.003f)
        return 0.0f;

    if(value > 0.997f)
        return 1.0f;

    return value;
}


// ============================================================
// Audio callback
// ============================================================

void AudioCallback(daisy::AudioHandle::InputBuffer in,
                   daisy::AudioHandle::OutputBuffer out,
                   size_t size)
{
    hw.UpdateAllControls();

    static bool engaged = false;

    if(hw.fsw_1.RisingEdge())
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
                distortion.Process(left);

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

    hw.seed.StartAudio(AudioCallback);

    while(true)
        daisy::System::Delay(10);
}
