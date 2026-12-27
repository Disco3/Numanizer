# Numanizer v0.1.0

A guitar synth for the Daisy Seed3 Pedal Dev Kit, inspired by the Tubeway Army album *Replicas*. The centre voice turns a picked line into a pair of beating pulse waves. The two outer positions cover lower-register riffs and string-ensemble chords.

## First sound

1. Plug the guitar into **IN LEFT** and connect **OUT LEFT** to a clean amp. For stereo ensemble, also connect **OUT RIGHT**. Use the kit’s usual pedal power supply.
2. Set the three-position **SW1** toggle to the centre. Try the full bridge humbucker on the Frankenstrat. Set the guitar volume full and mute the other strings.
3. Use the Electric Riff knob settings below. The pedal starts in bypass. Press **FSW1** to engage it. The red LED lights while the effect is on. The RGB LED shows the selected voice in either state.
4. Pick a few short notes on the D string, leave a gap, then hold one and bend it. You should hear the hollow double-pulse attack, the slow beating between oscillators and a continuous pitch bend. Try a little dry blend for a more immediate pick attack.

## Choose a voice with SW1

| Toggle | RGB LED | Voice | What to play |
| --- | --- | --- | --- |
| Left | Amber | **Machine Bass** | Separate low notes. A saw and a pulse sound an octave below the guitar. A little of the played octave helps each attack speak. |
| Centre | Green | **Electric Riff** | Single-note hooks and bends. Two slightly detuned pulse oscillators sound at the played pitch, with a quiet sub-octave underneath. Picking reopens a resonant four-pole low-pass filter. |
| Right | Blue | **Glass Strings** | Let a chord ring. Broad vowel-like resonances and three moving delay taps spread the guitar into a stereo ensemble. This voice processes all the strings together and preserves the notes of the chord. |

## Knobs and starting settings

Read these as approximate clock positions. Full wet means fully clockwise. Noon on VR6 gives unity gain after the voice and blend stages. Match the pedal to your own bypass level by ear.

| Control | Riff and bass function | Ensemble function | Electric Riff start | Machine Bass start | Glass Strings start |
| --- | --- | --- | --- | --- | --- |
| **VR1** | Filter cutoff | Brightness | 11:30 | Noon | 1:00 |
| **VR2** | Filter resonance | Vowel colour | 9:30 | 9:15 | 11:00 |
| **VR3** | Oscillator detune | Ensemble depth | 10:00 | 10:00 | 3:15 |
| **VR4** | Glide between connected notes | Swell time | 8:00 | 8:15 | 1:00 |
| **VR5** | Dry/wet blend | Dry/wet blend | Full wet | Full wet | Full wet |
| **VR6** | Output level | Output level | Noon | Noon | Noon |

For tighter riffs, turn VR4 all the way down and leave VR5 slightly below full. For a slower string entrance, turn VR4 up and briefly damp the strings between chords so the swell can restart. At full wet, palm-muting in the single-note voices works best when enough of the pitched note rings for the tracker to lock.

## Build and load

Use the same working libDaisy installation that builds the official Seed3 Pedal Dev Kit template. Extract the project folder into your DaisyExamples directory, alongside libDaisy. The expected layout is `DaisyExamples/Numanizer/Makefile` and `DaisyExamples/libDaisy/core/Makefile`.

In VS Code, use **File → Open Folder…** and open **Numanizer**, the folder containing both `Makefile` and `.vscode/tasks.json`. Press **Shift+Command+B** on Mac (**Ctrl+Shift+B** on Windows or Linux) to run **Daisy: Build**. A successful build writes `build/Numanizer.bin`. To clean first, choose **Terminal → Run Task… → Daisy: Clean and Rebuild**. **Daisy: Clean** removes generated build files.

You can also build from the Numanizer directory in Terminal.

```sh
make
```

To use a different libDaisy location, set `LIBDAISY_DIR` in the project Makefile or pass `LIBDAISY_DIR=/your/path/to/libDaisy` to each make command. The project uses the official `pedal_devkit.h` board support and its own DSP.

Flashing replaces the firmware currently on the Seed3. Keep the .bin or project for the pedal you want to return to. Connect the computer to the **USB-C port on the Seed3 module**. Hold **BOOT**, press and release **RESET**, then release **BOOT**. In VS Code choose **Terminal → Run Task… → Daisy: Build and Program** to build and then flash. **Daisy: Program DFU** flashes the existing binary. You can also flash an existing build from Terminal with this command.

```sh
make program-dfu
```

**Footswitch DFU (v0.2.0-dev5).** Use BOOT and RESET to install dev5 from dev4. Once dev5 is running, release both footswitches after power-up. Hold **FSW2**, then press and hold **FSW1** with it for two seconds. Releasing either switch before the two seconds cancels the request. After the hold, audio stops and the red and blue LEDs alternate three times. The Seed then enters USB DFU. Use the Seed3 module's USB-C port and the existing VS Code programming task. FSW1 on its own still toggles bypass in both Numan and Slayer modes.

**Daisy: Serial Monitor** reads the Mac USB serial device when the running firmware exposes a serial port. Numanizer v0.1.0 reports status through its LEDs.

The left input feeds both active outputs. Electric Riff and Machine Bass are dual mono. Glass Strings also works through the left output alone. Digital bypass passes each input to its corresponding output at unity. Voice and bypass changes crossfade over a few milliseconds.

## Project layout and GitHub

Numanizer is its own Git repository on `main`. The existing Mac setup puts it in `~/Documents/Daisy/DaisyExamples/Numanizer`, alongside PWM-Fuzz and the shared libDaisy checkout. Open Numanizer itself in VS Code.

| Path | What belongs here |
| --- | --- |
| `src/main.cpp` | Seed3 controls, LEDs, bypass and the audio callback |
| `src/numanizer.h`, `src/numanizer.cpp` | The synth voices, filters, envelope and ensemble |
| `src/pitch_tracker.h`, `src/pitch_tracker.cpp` | Single-note detection for the riff and bass voices |
| `.vscode/tasks.json`, `Makefile` | The six Daisy tasks and the project build |
| `build/` | Local compiler output, ignored by Git |
| `firmware/`, `dependencies.txt` | Versioned Seed3 binaries and the libDaisy and compiler versions used for each build, recorded in the same commit |

The project lives in the public [Disco3/Numanizer repository](https://github.com/Disco3/Numanizer). For a fresh working copy on the Mac, run the following from the DaisyExamples directory and open the cloned Numanizer folder in VS Code.

```sh
git clone https://github.com/Disco3/Numanizer.git
```

For each milestone, commit the source changes with a version-specific message and push to `main`. The first physical test is bypass followed by Electric Riff on the D string. Listen for a clean mute between notes, then hold and bend a note to check tracking. Once those checks pass, try an octave-down line and a sustained chord in the other two positions. The build archive and annotated tag commands are in [the firmware checkpoint guide](firmware/README.md).

## What has been checked

The DSP compiled on a desktop C++14 compiler and ran at a simulated 48 kHz with the same 48-sample callback size as the pedal. Chromatic sine and plucked-string tests covered D2 through E6. A whole-tone bend, octave-down output, chord preservation on both ensemble outputs, quiet muting, stereo bypass and transitions between voices also passed. In the simulated pluck tests the tracker first locked at about 32 ms on open low E and 12 ms on open high E. Audio I/O and pick strength can change what you feel on the board.

The preview uses modelled plucked strings as its dry input. A single master gain is shared by every section.

The macOS ARM build succeeded with Arm GNU Toolchain 15.3.rel2 (GCC 15.3.1). The linker reported 95,604 bytes of internal flash (72.94% of 128 KiB), and the build produced `build/Numanizer.bin`. Tracking with a real pickup and the listening test on the physical pedal are the next checks.

## References

Gary Numan describes playing the main melody on a Polymoog in his [Guardian interview](https://www.theguardian.com/music/2014/feb/18/how-we-made-are-friends-electric-gary-numan). The short glide and detuned pulse pair take inspiration from [Computer Music’s riff patch](https://www.musicradar.com/news/the-40-greatest-synth-sounds-of-all-time-no-13-gary-numan-are-friends-electric).

The hardware and programming procedure follow the [Daisy Seed3 Pedal Dev Kit guide](https://github.com/daisyaudio/Seed3-DevKit-Pedal).
