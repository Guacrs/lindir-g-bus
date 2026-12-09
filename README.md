# Lindir G Bus

Personal-use stereo bus compressor Audio Unit for Logic Pro, a sibling of [Lindir EQ](https://github.com/Guacrs/lindir-eq). It follows the controls and behaviour of the centre-section bus compressor on a 4000 G-series console: a stepped ratio of 2:1, 4:1, or 10:1, stepped attack and release with an Auto release position, one detector for both channels, and a moving-needle gain-reduction meter. On top of the console's controls it has a dry/wet mix, a high-pass on the detector, and an external sidechain key. The editor is resizable, with input and output peak meters either side of the needle. There is no lookahead and no reported latency.

Manufacturer **Guacrs**. Product name **Lindir G Bus**.

| Audio Unit field | Value |
| --- | --- |
| Type | `aufx` (`kAudioUnitType_Effect`) |
| Plugin code | `Lngb` |
| Manufacturer code | `Guac` |

Validate an installed copy with:

```bash
auval -v aufx Lngb Guac
```

![Editor](docs/editor.png)

## Controls

| Control | Range | Default |
| --- | --- | --- |
| Threshold | −40 dBFS to 0 dBFS, 0.1 dB steps | −10 dB |
| Ratio | 2:1, 4:1, 10:1 | 4:1 |
| Attack | 0.1, 0.3, 1, 3, 10, 30 ms | 10 ms |
| Release | 0.1, 0.3, 0.6, 1.2 s, Auto | Auto |
| Make-Up | −10 dB to +20 dB | 0 dB |
| Mix | 0% to 100% | 100% |
| SC HPF | Off, 60, 90, 150, 250 Hz | Off |
| Ext Key | Internal or External | Internal |
| Bypass | on or off | off |

Double-click a knob to return it to its default. Click the needle or either peak meter to clear its peak hold. Every knob and button has a hover hint.

## Layout

- `Source/DSP` renders audio. `BusCompressor` is the whole path, run sample by sample. The detector reads the key, which is the track's own input or the Audio Unit sidechain, through the optional high-pass. It takes the larger absolute value of the two key channels, so the compressor is stereo linked and one gain is applied to both main channels. That peak in dB goes through `GainComputer`, a quadratic soft knee 6 dB wide centred on the threshold, with a slope of 1 − 1/ratio above it. `Ballistics` smooths the resulting gain reduction in the log domain. Attack and release are one-pole time constants, so a step reaches 63% of its size after the stated time. Auto release runs two followers: a fast one that releases over 0.1 s, and a slow one that charges from the fast one over 0.6 s and releases over 1.5 s. The applied reduction is the larger of the two, so a short transient lets go in about 0.14 s and three seconds of steady compression takes about 2 s to fall to a quarter. The time constants are original choices, not measurements of a console. Make-up gain applies to the compressed signal, and Mix blends that with the untouched input, so 0% is the dry signal sample for sample. Make-up and Mix ramp over 20 ms. The sidechain high-pass is a second-order Butterworth, a topology-preserving state-variable filter, on the detector feed only. With no reduction, no make-up, and a full mix, the gain is exactly 1, so the audio is bit-exact. `LevelMeter` is the lock-free stereo peak meter from Lindir EQ, used for input and output.
- `Source/State` owns the `AudioProcessorValueTreeState` parameters and the session `ValueTree`. Ids are `threshold`, `ratio`, `attack`, `release`, `makeup`, `mix`, `scFilter`, `scSource`, and `bypass`. Later stages append ids after these so an older session still opens. The session tree stores `schemaVersion` 1 and `editorWidth`. A parameter a session does not name opens at its default.
- `Source/UI` is drawn with JUCE vector graphics in the Lindir EQ palette. `NeedleMeter` reads 0 to 20 dB of gain reduction, resting on the right at 0 and swinging left, with a warm band from 12 dB. It reads the largest reduction of each audio block from an atomic at 30 frames a second, and gives the needle its own ballistics, a 30 ms rise and a 180 ms fall, so it moves like a coil rather than a peak meter. A held peak is marked on the scale and printed in the corner. `KnobLook` draws continuous knobs with a value arc and stepped knobs with a dot per position. The window keeps its aspect ratio from 75% to 200% and its width is saved with the session.
- `tests` links the same processor the plug-in uses and runs through CTest.

The ext key falls back to the track's own input when no sidechain is routed, and the header says so in red. Choose the key track in Logic's Side Chain menu at the top of the plug-in window.

The gain computer follows Giannoulis, Massberg, and Reiss, "Digital Dynamic Range Compressor Design — A Tutorial and Analysis", *Journal of the Audio Engineering Society* 60(6), 2012, as does the log-domain smoothing ("smooth decoupled" in that paper). The sidechain filter follows Vadim Zavalishin, *The Art of VA Filter Design*.

## Build

Same toolchain as Lindir EQ: a Mac with Xcode, CMake 3.22 or newer, and Ninja. The Audio Unit target is macOS-only. CI uses the `macos-15` runner and Xcode 16.4. For now the workflow runs only when started by hand from the Actions tab (`workflow_dispatch`), so pushes, tags, and pull requests spend no Actions minutes. A manual run builds the universal binary, runs the unit tests and `auval`, and renders the editor screenshot. JUCE 7 still calls `CGWindowListCreateImage`, which the macOS 26 SDK marks unavailable, so a newer default Xcode has to be pointed at the 16.4 toolchain first:

```bash
export DEVELOPER_DIR=/Applications/Xcode_16.4.app/Contents/Developer
export MACOSX_DEPLOYMENT_TARGET=11.0
```

Configure a universal binary the same way CI does:

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build
ctest --test-dir build --output-on-failure
```

CMake fetches JUCE `7.0.14-security` and Catch2 `v3.9.1`. The plug-in bundle is written under `build/LindirGBus_artefacts/Release/AU/Lindir G Bus.component`.

Unit tests cover the static curve (no reduction below the knee, the slope above it, continuity and monotonicity through it), every attack and release switch position as a time constant at 44.1, 48, and 96 kHz, release settling to exactly zero, auto release letting go of a transient faster than sustained compression, the steady-state reduction of a level over threshold, stereo linking, an external key that ducks the track while the internal key ignores it, the fallback when no sidechain is routed, the sidechain high-pass's corner and slope and its effect on a 40 Hz tone, bypass and below-threshold bit-exactness, make-up gain, 0% and 50% mix, mono, supported and rejected layouts, state round-trip, a session missing parameters, fast automation of every parameter, the needle's mapping and ballistics, the stepped knobs, and the saved editor size. On Linux or Windows the same tests configure and run; the `.component` is not built there. `LindirGBusScreenshot` renders `LindirGBus-editor.png` on either platform.

## Install on a Mac

Ad-hoc sign the bundle if macOS has not already, then copy it into the user Audio Unit folder:

```bash
COMPONENT="build/LindirGBus_artefacts/Release/AU/Lindir G Bus.component"
codesign --force --deep --sign - "$COMPONENT"
mkdir -p ~/Library/Audio/Plug-Ins/Components
ditto "$COMPONENT" ~/Library/Audio/Plug-Ins/Components/"Lindir G Bus.component"
auval -v aufx Lngb Guac
```

Restart Logic Pro, or rescan plug-ins, and load **Lindir G Bus** from the Guacrs manufacturer list.

## Licence

The repository is public. Lindir G Bus is free software licensed under the GNU General Public License version 3, or any later version, for personal use. See [LICENSE](LICENSE).

It is built with [JUCE](https://juce.com) 7.0.14-security, Copyright Raw Material Software Limited, used under the GPL as in Lindir EQ. The GPL build shows the JUCE splash screen; that splash is part of the GPL terms and is left enabled (`JUCE_DISPLAY_SPLASH_SCREEN=1`). Unit tests use [Catch2](https://github.com/catchorg/Catch2) v3.9.1, licensed under the Boost Software License 1.0.

This project is not affiliated with or endorsed by Solid State Logic. SSL and the console names are trademarks of their owners and are used here only to describe the behaviour this plug-in follows. The interface, time constants, and code are original; no circuit, panel artwork, or measurement of a commercial unit is reproduced.
