#include "pedal_devkit.h"
#include "numanizer.h"

namespace
{
daisy::pedal_devkit::Hardware hw;
numanizer::Pedal pedal;
using numanizer::Voice;

Voice ToggleVoice()
{
    switch(hw.sw1.Read())
    {
        case daisy::Switch3::POS_LEFT:  return Voice::Bass;
        case daisy::Switch3::POS_RIGHT: return Voice::Strings;
        default:                        return Voice::Riff;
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

void AudioCallback(daisy::AudioHandle::InputBuffer in,
                   daisy::AudioHandle::OutputBuffer out, size_t size)
{
    hw.UpdateAllControls();
    static bool engaged = false;
    if(hw.fsw_1.RisingEdge())
        engaged = !engaged;

    // The three-position toggle is read directly by libDaisy. Require a
    // stable reading for 12 consecutive 1 ms callbacks before changing voice.
    static Voice previous = Voice::Riff, selected = Voice::Riff;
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

    numanizer::Panel panel;
    panel.tone = hw.pot[0].Value();
    panel.resonance = hw.pot[1].Value();
    panel.spread = hw.pot[2].Value();
    panel.glide = hw.pot[3].Value();
    panel.mix = EndStops(hw.pot[4].Value());
    panel.level = EndStops(hw.pot[5].Value());
    pedal.SetControls(selected, engaged, panel);

    hw.led1.Set(engaged ? 1.0f : 0.0f);
    if(selected == Voice::Riff)
        hw.led2.Set(0.0f, 1.0f, 0.0f);
    else if(selected == Voice::Bass)
        hw.led2.Set(1.0f, 0.65f, 0.0f);
    else
        hw.led2.Set(0.0f, 0.0f, 1.0f);
    hw.led1.Update();
    hw.led2.Update();

    for(size_t i = 0; i < size; ++i)
    {
        const numanizer::Stereo signal = pedal.Process(in[0][i], in[1][i]);
        out[0][i] = signal.left;
        out[1][i] = signal.right;
    }
}
} // namespace

int main()
{
    hw.Init();
    hw.seed.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.seed.SetAudioBlockSize(48);
    pedal.Init();
    hw.seed.StartAudio(AudioCallback);
    while(true)
        daisy::System::Delay(10);
}
