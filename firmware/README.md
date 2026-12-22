# Firmware checkpoints

Keep each versioned Seed3 binary here as `Numanizer-V<version>.bin`. The first checkpoint is `Numanizer-V0.1.0.bin`. Run these commands from the Numanizer directory on the Mac that builds the firmware.

## Save a successful build

Run **Daisy: Clean and Rebuild** in VS Code. When the build succeeds, record the dependency versions and copy that exact binary before changing the source or toolchain. These commands use the project's standard sibling libDaisy location and the ARM compiler on the Mac's PATH.

```sh
libdaisy_commit=$(git -C ../libDaisy rev-parse --verify HEAD) &&
compiler_version=$(arm-none-eabi-g++ -dumpfullversion -dumpversion) &&
cp build/Numanizer.bin firmware/Numanizer-V0.1.0.bin &&
printf 'Target = Daisy Seed3 Pedal Dev Kit\nlibDaisy = ../libDaisy\nlibDaisy commit = %s\nARM C++ compiler = arm-none-eabi-g++ %s\nDaisySP = unused by this firmware\n' \
  "$libdaisy_commit" "$compiler_version" > dependencies.txt
```

Check the two files match. Then commit and push this build checkpoint after the GitHub remote is set up.

```sh
cmp build/Numanizer.bin firmware/Numanizer-V0.1.0.bin &&
git add -- dependencies.txt firmware/Numanizer-V0.1.0.bin &&
git commit -m "V0.1.0 - Archive first Seed3 build for bench testing" &&
git push -u origin main
```

## Mark a tested version

Flash the same build with **Daisy: Program DFU**. Check bypass and Electric Riff first, then Machine Bass and Glass Strings. Record what you heard under **What has been checked** in the main README. Once this version passes the checks you want to keep, tag the commit containing the results.

```sh
git add -- README.md &&
git commit -m "V0.1.0 - Record Numanizer pedal test results" &&
git tag -a v0.1.0 -m "V0.1.0 - Tested on the Seed3 Pedal Dev Kit" &&
git push origin main --follow-tags
```

For later versions, use the new version number in the binary filename, commit message and tag. To bring a particular sound back to the pedal, the Daisy Web Programmer can flash its archived binary through the Seed3 module's USB-C port in DFU mode.
