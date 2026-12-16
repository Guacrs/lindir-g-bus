# Lindir G Bus

Personal-use stereo bus compressor Audio Unit for Logic Pro, a sibling of [Lindir EQ](https://github.com/Guacrs/lindir-eq). It models the centre-section bus compressor of a 4000 G-series console from its circuit and from published measurements of a real unit: a feedback detector, a ratio switch that also moves the threshold and the knee, the console's RC timing network including the stacked Auto release, make-up gain that the detector never hears, and a linear 0–20 dB gain-reduction meter. On top of the console's controls it has a dry/wet mix, a high-pass on the detector, and an external sidechain key, and the auto-fade from the console's fader system. The editor is a vertical console-style module. There is no lookahead. With Oversample off it reports no latency; at 2x or 4x it reports a short, fixed latency that Logic compensates for.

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

<img src="docs/editor.png" alt="Editor" width="360">

## Install in Logic Pro, step by step

There is no ready-made download yet, so the plug-in has to be built once. Option A builds it on your Mac and costs nothing. Option B has GitHub build it, which uses GitHub Actions minutes.

### Option A: build it on your Mac

1. **Install the tools.** Install Xcode from the App Store and open it once so it finishes setting up. Then install [Homebrew](https://brew.sh) and run:
   ```bash
   brew install cmake ninja
   ```
2. **Download the code.**
   ```bash
   git clone https://github.com/Guacrs/lindir-g-bus.git
   cd lindir-g-bus
   ```
3. **Build.** The first build downloads JUCE and takes a few minutes.
   ```bash
   export MACOSX_DEPLOYMENT_TARGET=11.0
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
   cmake --build build
   ```
   If it stops with an error about `CGWindowListCreateImage` being unavailable, your Xcode is newer than JUCE 7 supports. Download Xcode 16.4 from [Apple's developer downloads](https://developer.apple.com/download/all/), put it in Applications as `Xcode_16.4.app`, run `export DEVELOPER_DIR=/Applications/Xcode_16.4.app/Contents/Developer`, delete the `build` folder, and repeat this step.
4. **Install the plug-in.**
   ```bash
   COMPONENT="build/LindirGBus_artefacts/Release/AU/Lindir G Bus.component"
   codesign --force --deep --sign - "$COMPONENT"
   mkdir -p ~/Library/Audio/Plug-Ins/Components
   ditto "$COMPONENT" ~/Library/Audio/Plug-Ins/Components/"Lindir G Bus.component"
   ```
5. **Check it.** This should end with `AU VALIDATION SUCCEEDED`:
   ```bash
   killall -9 AudioComponentRegistrar 2>/dev/null; auval -v aufx Lngb Guac
   ```
6. **Open it in Logic.** Restart Logic Pro. On a stereo track or the Stereo Out, click an empty Audio FX slot and choose **Audio Units → Guacrs → Lindir G Bus**. If it is missing, open **Logic Pro → Settings → Plug-in Manager**, select **Guacrs**, and click **Reset & Rescan Selection**.

### Option B: let GitHub build it (uses Actions minutes)

1. On GitHub, open the repository's **Actions** tab, choose **CI** on the left, click **Run workflow**, keep `main`, and click the green **Run workflow** button.
2. When the run finishes (about 15 to 30 minutes), open it and download **LindirGBus-AU** under Artifacts. Unzip it, and unzip the `LindirGBus-AU.zip` inside it, until you have `Lindir G Bus.component`.
3. In Terminal, type `COMPONENT=` (no space after the `=`), drag `Lindir G Bus.component` from Finder into the Terminal window, and press Return. Then clear the download quarantine and install:
   ```bash
   xattr -cr "$COMPONENT"
   mkdir -p ~/Library/Audio/Plug-Ins/Components
   ditto "$COMPONENT" ~/Library/Audio/Plug-Ins/Components/"Lindir G Bus.component"
   killall -9 AudioComponentRegistrar 2>/dev/null; auval -v aufx Lngb Guac
   ```
4. Open it in Logic as in step 6 of Option A.

Pushing a version tag (for example `git tag v0.2.1 && git push origin v0.2.1`) runs the same build and publishes a GitHub release with `LindirGBus-AU.zip` attached, which then works as a download for steps 2 to 4. Each tag uses Actions minutes.

### Using it

- **Quick start on a mix bus:** Ratio 2 or 4, Attack 10 or 30, Release Auto, then turn Threshold down until the needle moves 1 to 4 dB on the loudest parts. Use Make-Up to match the level with IN on and off.
- **Sidechain:** pick the key track in the **Side Chain** menu at the top of the plug-in window, then press **EXT KEY**. The dot under EXT KEY turns red if no sidechain is routed.
- **Auto-fade:** set **RATE**, press **AUTO FADE** to fade out, and press it again to fade back in.
- **Undo, A/B, and presets:** the bar along the bottom has UNDO and REDO (Cmd+Z and Shift+Cmd+Z with the plug-in window focused), the A/B button and its copy button, and PRESETS.
- **Old sessions:** a session saved with v0.1.0 opens with **MODEL** lit and keeps its old sound. Turn MODEL off for the console model.

### Update or remove

To update, pull the new code (`git pull`), repeat steps 3 to 5, and restart Logic. To remove it, delete `~/Library/Audio/Plug-Ins/Components/Lindir G Bus.component` and restart Logic.

## Controls

| Control | Range | Default |
| --- | --- | --- |
| Threshold | −40 dBFS to 0 dBFS, 0.1 dB steps. Sets the 10:1 knee; 4:1 and 2:1 sit lower | −10 dB |
| Make-Up | −10 dB to +20 dB | 0 dB |
| Attack | 0.1 ms to 30 ms, anywhere between; the console's 0.1, 0.3, 1, 3, 10, and 30 ms and the extended 20 ms are marked | 10 ms |
| Release | 0.1 s to 1.2 s, anywhere between, or Auto at the top; the console's 0.1, 0.3, 0.6, and 1.2 s and the extended 0.4 and 0.8 s are marked | Auto |
| Ratio | 2:1, 4:1, 10:1 | 4:1 |
| EXT (Extended) | off: the console's ratio switch; lit: Ratio gains the positions below, and Range appears | off |
| Ratio, Extended | 1.5:1, 2:1, 3:1, 4:1, 10:1, 20:1, Limit | 4:1 |
| Range | 1 dB to 20 dB, or Off: the most the compressor will reduce | Off |
| IN | compressor in or out (the host's bypass) | in |
| SC HPF | Off, or 20 Hz to 500 Hz | Off |
| Ext Key | Internal or External | Internal |
| Stereo | LINK, SUM, DUAL, M/S: how a stereo key drives the gain | LINK |
| Mix | 0% to 100% | 100% |
| PAR (mix mode) | off: Mix blends dry and compressed; lit: the dry signal stays at full level and Mix adds the compressed signal | off |
| Trim | output level, −18 dB to +18 dB | 0 dB |
| Rate | auto-fade time, 1 s to 60 s | 10 s |
| Auto Fade | fades the output down; press again to fade back up | up |
| Model | Console, or the v0.1 engine | Console |
| Headroom | Clean, or 28 dB down to 4 dB in 4 dB steps: how far above 0 dBu (−18 dBFS) the console's stages clip | Clean |
| Oversample | Off, 2x, 4x: runs the detector and the gain stage at a higher rate | Off |
| Noise | off, or a console noise floor about −106 dBFS on each side | off |

The bar along the bottom:

- **UNDO and REDO:** step back and forward through your edits, up to 100 of them. A knob drag is one step. Automation the host plays is not recorded, and an undo leaves it alone. Opening a session and switching between A and B start a fresh history. Loading a preset, or Default Settings, is one step you can undo.
- **A and A>B:** the first button switches between two complete settings, A and B, so you can compare them; B starts as a copy of A. The second copies the one you hear onto the other. Both are kept with the session.
- **PRESETS:** shows the preset's name once one is loaded or saved. Its menu loads a saved preset, saves over the current one, saves under a new name, deletes the current one, returns the controls to their defaults, and opens the preset folder, `~/Library/Audio/Presets/Guacrs/Lindir G Bus`. Presets are `.lindirpreset` files, the same format Lindir EQ uses, one per file, so they can be copied between Macs.

IN, Auto Fade, and Oversample are left out of undo, A/B, and presets, because they are switches you use while playing or a quality setting that changes the latency.

Drag a knob up or down; its value shows while you drag. Double-click returns it to its default. Click the meter to clear the peak hold. Every control has a hover hint. The small dot under Ext Key turns red when the external key is chosen but no sidechain is routed; the detector then uses this track. Choose the key track in Logic's Side Chain menu at the top of the plug-in window.

With PAR lit, Mix works as parallel compression: the dry signal stays at full level and the knob adds the compressed signal on top, as on SSL's The Bus+, so the level rises as Mix goes up; at 0% it is the dry input, bit-exact. Trim sets the output level after everything else, colour included, for matching the level with IN off; it is bypassed with the compressor, and 0 dB is bit-exact. Both ramp over 20 ms.

STEREO sets how a stereo key drives the gain. LINK is the console's: the louder channel sets one gain for both, so the stereo image holds. SUM hears the average of left and right, so a sound on one side alone reduces less. DUAL gives each channel its own detector and gain, which can move the image. M/S compresses the mid, (L + R) / 2, and the side, (L − R) / 2, apart and puts them back together, so a wide reverb can be held down without touching the centre; with colour on, the VCA's distortion on both sides follows the larger of the two reductions. With a mono track every setting is LINK. Changing it while playing crossfades over 20 ms.

EXT, between Attack and Release, adds the switch positions SSL put on its later bus compressors: 1.5:1, 3:1, 20:1, and Limit ratios, a 20 ms attack, and 0.4 s and 0.8 s releases. While it is lit, the console's ratio switch is replaced by an extended one and a Range knob appears beside it. Turning EXT on sets the extended ratio to where the console one was, so the sound does not change until you move it; turning it off goes back to the console ratio as you left it. Since v0.3.5 Attack and Release turn smoothly whether EXT is lit or not, so the 20 ms attack and the 0.4 and 0.8 s releases are marks on those knobs. Range caps the reduction: the gain holds at the cap while the detector carries on as before, so it lets go as usual, and a change ramps over 20 ms. Limit is a 50:1 ratio. Only 2:1, 4:1, and 10:1 were measured on a G384; the threshold offset and knee of the other ratios follow the measured ones by their slope, between and beyond them, so they are an estimate. Range and the extended ratio do nothing while EXT is off.

Oversample runs the detector and the gain stage at two or four times the session rate, with linear-phase half-band filters, so peaks that fall between samples are read at their true level and fast gain changes alias less. It adds a few milliseconds of latency, which Logic compensates for; Off has none and is the same as v0.2.3. Changing it while playing fades the output out and back in over 5 ms each way.

NOISE, between Headroom and Oversample, adds a very low noise floor, as a console's bus output has: white, different on left and right, about −106 dBFS RMS on each side (−88 dBu with 0 dBu at −18 dBFS). That level is a choice in the range quoted for consoles of the era, not a measurement of a G384. It joins after Trim and before Auto Fade, so a fade takes it down; it is left out with IN off, and it is the same on every render. Off adds nothing.

Headroom adds the console's analog colour to the compressed signal: its input stage, the VCA, and its output stage. The number is how far above the console's operating level, 0 dBu taken as −18 dBFS, the stages start to clip, so lower numbers are more colour. With a 1 kHz tone at −12 dBFS and no reduction, the distortion is about 0.01% at 28 dB, 0.16% at 20 dB, 2.3% at 12 dB, and 15% at 4 dB. Clean leaves it out and is bit-exact. The dry side of Mix is never coloured. Use it with Oversample at 2x or 4x at the lower settings, where the clipping makes harmonics that can alias.

## How the console model works, and where each number comes from

What is measured, what is from the circuit, and what is a choice of this project are kept apart below. [docs/measurements.md](docs/measurements.md) is the bench report written by `LindirGBusMeasure`, which runs both engines through the same tests and prints them next to the hardware figures.

- **Feedback detector.** The console's sidechain listens after a sidechain VCA that follows the reduction, so it mostly behaves as a feedback compressor (Gyraf's notes on the circuit; Sound On Sound's compressor topology article; UA's notes on their model). Here the detector level is the key's peak minus the current reduction, and the reduction is solved each sample with backward Euler and a safeguarded Newton step, because a one-sample-delayed loop at 0.1 ms and 10:1 would oscillate. A consequence the measured unit shows too (Thompson and Heilemann, DAFx26): the effective attack is much faster than the switch says. In this model it is the setting divided by the ratio, so 30 ms at 4:1 reaches 63% in 7.5 ms.
- **Dominant stereo link.** Each key channel is rectified and the larger sets one gain for both channels, as UA describes the console and as SSL's later units call their classic stereo mode. A summed (L+R) key, as in some clones, is the SUM setting of STEREO, not the default.
- **Ratio moves the threshold and the knee.** On the console, the ratio switch sets the rectifier's gain and an offset, so lower ratios start compressing lower and keep the loudness similar (SSL's and UA's manuals). The measured G384 at one threshold reduces a 0 dBFS sine by 14.5, 16.3, and 16.7 dB at 2:1, 4:1, and 10:1, with knees about 3.9 dB and 0.8 dB wide at 2:1 and 4:1 and close to hard at 10:1 (Thompson and Heilemann's dataset, as reported against a circuit model in chijenpeng/classic-bus-compressor). The curve here is fitted to those six numbers: the knee of 4:1 sits 3.2 dB and of 2:1 10.4 dB below the threshold knob, and the knees are 3.9, 0.8, and 0.2 dB. Measured through the full loop after one global calibration, the model gives 14.1–14.6, 16.1–16.5, and 16.7–17.0 dB depending on attack (sag between sine peaks), and knees of 4.1, 0.9, and 0.3 dB.
- **Timing network.** The detector charges a capacitor through the attack resistor while it is above it, and the capacitor discharges through the release resistor; the capacitor voltage is the reduction in dB (the VCAs are decilinear). Fixed releases are the switch values as time constants. Auto is the console's two RC cells in series: 91k across 0.47 µF (43 ms) and 750k across 6.8 µF (5.1 s). That pairing is the one GroupDIY members measured on original units; the widely copied GSSL schematic swaps the two resistors. After a 10 ms burst the reduction falls to 37% in 49 ms; after one second of compression it takes 3.6 s, and the last 10% takes about 10 s.
- **Make-up and the VCAs.** Make-up is summed into the audio VCAs' control only, so it never changes the detector. The audio VCAs see the reduction through a 22.7 µs control pole, the console's VCA control network as reported from the 82E27 drawing.
- **Distortion.** With Headroom on Clean, the gain cell is modelled as clean. Under gain reduction the model's distortion comes from the gain moving inside each cycle. At 500 Hz with 12 dB of reduction at 4:1 it measures 0.09% to 0.37% depending on attack and release, against 0.22% from a bench test of an SSL 500-series G-bus at 12 dB of compression (GroupDIY, 2021; settings not stated). Nothing was tuned toward that figure.
- **Analog colour.** Headroom is a design of this project, not a fit to measurements of the console's stages. Each op-amp stage is a clipper with unity small-signal gain, `x / (1 + |x/c|³)^(1/3)`, so it stays close to linear until the signal nears its ceiling `c`; the positive half-wave clips 10% higher than the negative at the input and 6% lower at the output, which adds even harmonics near clipping. The VCA adds a second-harmonic term that grows by 0.13% of the ceiling per dB of reduction, chosen so that at 12 dB of reduction and 12 dB under the ceiling it gives about 0.2%, the bench figure above. The order is input stage, VCA, make-up, output stage, then a 2 Hz DC blocker. Turning it on or off crossfades over 20 ms, and a headroom change ramps the ceiling over 20 ms.
- **Meter.** The console's meter is a linear 1 mA coil driven by the control voltage at about 50 µA/dB, 20 dB full scale (Gyraf). Here the needle reads 0 on the left to 20 on the right and follows the block's largest reduction with a 30 ms rise and 180 ms fall. Those two times are a choice, not a measurement.
- **Auto-fade.** The console's timed fade, 1 to 60 s, following an exponential amplitude curve (UA's manual): the gain moves linearly in dB from 0 to −80 dB over the rate, then to silence, and back up at the same rate. The −80 dB floor is a choice. The fade belongs to the console's fader, not the compressor, so it keeps running while IN is off.
- **Still guessed.** The fixed release times are taken at face value; component values read from the service drawings by forum members suggest the real 0.3–1.2 s time constants may be shorter, which nobody has confirmed. The meter's mechanics are not modelled, and the colour stages are a design, not a measurement. The Extended ratios other than 2:1, 4:1, and 10:1 have no measurement behind their knee and threshold offset.

Sessions saved by v0.1.0 do not name the model parameter and open on the v0.1 engine, so they sound the same. Switch Model off to move one to the console model.

## Layout

- `Source/DSP` renders audio. `ConsoleDetector` holds the console curve and the timing network. `BusCompressor` runs the detector, the gain, make-up, mix, and the auto-fade, sample by sample, and keeps the v0.1 engine (`GainComputer` and `Ballistics`). Both detectors run all the time, so the Model switch crossfades the applied reduction over 30 ms instead of jumping. The threshold ramps over 20 ms, so automation does not step within or between blocks. A non-finite input sample is read as silence by the detector, so one Inf or NaN cannot latch the gain. A second `prepareToPlay`, as when Logic changes its buffer size, keeps the detectors, the fade, and the ramps where they are. IN and bypass crossfade over 10 ms, then pass the input bit-exact; only the auto-fade, which is the fader's and not the compressor's, still acts while IN is off. Settings from a loaded session are applied by the audio thread at the start of its next block, never from the thread that loads the session. The sidechain high-pass is a second-order Butterworth, a topology-preserving state-variable filter, on the detector feed only, so its cutoff can move while playing without the filter going unstable. With no reduction, no make-up, a full mix, and no fade, the gain is exactly 1, so the audio is bit-exact. With Oversample at 2x or 4x, the processor upsamples the main input and the external key with JUCE's linear-phase half-band filters, runs the compressor at the higher rate, and downsamples; the dry path of the bypass crossfade and the bypassed signal go through a plain delay of the same length, so bypass is the input, delayed and bit-exact. The latency is reported to the host and changes only after a 5 ms fade out.
- `Source/State` owns the `AudioProcessorValueTreeState` parameters and the session `ValueTree`. Ids are `threshold`, `ratio`, `attack`, `release`, `makeup`, `mix`, `scFilter`, `scSource`, `bypass`, and, appended in v0.2.0, `model`, `autoFade`, and `fadeRate`, in v0.2.4 `oversampling`, in v0.2.5 `headroom`, in v0.2.6 `scHpfHz`, in v0.3.1 `outputTrim` and `mixMode`, in v0.3.2 `extended`, `extRatio`, `extAttack`, `extRelease`, and `range`, in v0.3.3 `stereoMode`, in v0.3.4 `noise`, and in v0.3.5 `attackMs` and `releaseS`. The session tree stores `schemaVersion` 10, `editorWidth`, the preset name, and the A/B state (which slot is playing and the other slot's settings). `ParameterHistory` keeps undo and redo as snapshots of the settings; it commits an edit once the parameter has been still for 250 ms and no gesture is open, and counts it only if the user touched the editor shortly before or the host is not playing. `CompareSlots` and `PresetLibrary` use the same snapshot, so A/B and presets hold exactly what undo does. All three come from Lindir EQ. A parameter a session does not name opens at its default, except `model`, which opens on v0.1 when missing, and `scHpfHz`, which takes the frequency of the session's old `scFilter` step (Off, 60, 90, 150, or 250 Hz); those values are written into the loaded tree before it is applied, so the host sees one load. `scFilter` stays in the parameter list so older sessions load, but it no longer drives the filter, so an automation lane recorded on it in an older Logic project has no effect; record it again on SC HPF. The same goes for `attack`, `release`, `extAttack`, and `extRelease` from v0.3.5: a session or preset that does not name `attackMs` and `releaseS` takes the times its switches were on (the extended ones if EXT was lit, the console's if not), written into the loaded tree or snapshot before it is applied, and an automation lane recorded on the old switches has no effect; record it again on Attack and Release.
- `Source/UI` draws the module in vector graphics: a powder-coat panel, engraved section brackets, knurled knobs with dot scales and legends, square lamp buttons, and `NeedleMeter`. The window keeps its aspect ratio from 75% to 200% and its width is saved with the session. The panel artwork and wordmark are original.
- `tools/Measure.cpp` is the bench report. `tools/RenderEditor.cpp` renders `docs/editor.png`.
- `tests` links the same processor the plug-in uses and runs through CTest.

The gain computer of the v0.1 engine follows Giannoulis, Massberg, and Reiss, "Digital Dynamic Range Compressor Design — A Tutorial and Analysis", *Journal of the Audio Engineering Society* 60(6), 2012. The sidechain filter follows Vadim Zavalishin, *The Art of VA Filter Design*. The hardware figures come from Benjamin R. Thompson and Michael C. Heilemann, "Evaluating Dynamic Range Compressor Models Using Control-Voltage Measurements: An Approach and Dataset", DAFx26 (arXiv 2606.18573, dataset DOI 10.60593/ur.d.31892026); from chijenpeng/classic-bus-compressor's comparison against that dataset; from Gyraf's SSL clone notes; and from GroupDIY threads on the auto-release network and on G-bus distortion.

## Build

Same toolchain as Lindir EQ: a Mac with Xcode, CMake 3.22 or newer, and Ninja. The Audio Unit target is macOS-only. CI uses the `macos-15` runner and Xcode 16.4. The workflow runs when a version tag such as `v0.2.1` is pushed, and when started by hand from the Actions tab. Ordinary pushes and pull requests spend no Actions minutes. A run builds the universal binary, runs the unit tests and `auval`, and renders the editor screenshot; a tag run also publishes a GitHub release with `LindirGBus-AU.zip` attached. JUCE 7 still calls `CGWindowListCreateImage`, which the macOS 26 SDK marks unavailable, so a newer default Xcode has to be pointed at the 16.4 toolchain first:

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

Unit tests cover, for the console engine: the feedback curve inverting the feed-forward one, the three measured reductions at one threshold, the knee and threshold order across ratios, the loop settling on the static curve, the effective attack as the setting over the ratio, stability at 0.1 ms and 10:1 at 44.1 and 96 kHz, each fixed release as an RC constant, the Auto network's charge split and the two cells' decay, short and long bursts, make-up not reaching the detector, and the auto-fade's dB-linear ramp, silence, and bit-exact return. For both engines: stereo linking, the external key and its fallback, the sidechain high-pass, bypass and below-threshold bit-exactness, make-up, 0% and 50% mix, mono, layouts, state round-trip, a v0.1 session opening on v0.1, fast automation of every parameter, the needle, the stepped knobs, the IN button, and the saved editor size. For the v0.1 engine: its curve, time constants, and auto release. Regression tests for the v0.2.1 review fixes: a loaded session applied on the next block with no ramp, the fade and reduction surviving a buffer-size change, Inf and NaN not latching the gain on either engine, bypass and model switches staying click-free, the meter peak surviving until read, a v0.1 session never passing through the Console default, a ramped threshold step, and a two-thread stress test (tagged `[threads]`) that loads, saves, and automates from a second thread while the audio thread renders. Regression tests for the v0.2.3 fixes: the reported version matches the newest shipped stage in `ROADMAP.md`, and the auto-fade keeps running, and finishes, while IN is off. For v0.2.4 oversampling: Off by default and in older sessions, the latency reported at 2x and 4x and restored from a saved session, the input passed through delayed by exactly that latency below threshold and bit-exact when bypassed, a 12 kHz sine whose peaks fall between samples read 3 dB low at Off and at its true level at 4x, click-free switching while playing, the external key, blocks larger than the prepared size, and mono. For v0.2.5 colour: Clean by default and in older sessions, unity gain at low level and a bounded, asymmetric clip, distortion rising as the headroom falls, even harmonics near clipping, the VCA's distortion growing with reduction, no DC, Mix at 0% bit-exact dry, click-free headroom changes with a bit-exact return to Clean, and colour with oversampling and on the v0.1 engine. For v0.2.6: SC HPF Off by default and shown in Hz, each older step carried over to the same frequency, a saved frequency restored and the old step no longer driving it, the filter 3 dB down at its cutoff from 20 to 500 Hz at 44.1, 48, and 192 kHz, cutoffs between the old steps changing the reduction, and a fast sweep staying stable. For v0.3.0: an edit undone and redone, a slow drag recorded as one step and playback automation as none, a new edit dropping the redo branch, a bounded history, undo straight after an edit, bypass, auto-fade, and oversampling left out, a loaded session clearing the history, A and B holding separate settings and copying, A/B and the preset name kept with the session, a preset saved, listed, loaded as one undo step, and reset with Default Settings, odd names and foreign or newer preset files, and the editor's shortcuts and bar buttons. For v0.3.1: trim and Blend by default and in older sessions, the trim scaling the output by exactly its gain with and without colour, the trim bypassed with IN, Parallel differing from Blend by exactly Mix times the dry input at 100, 50, and 25%, Parallel at 0% bit-exact dry, click-free mode and trim changes, both kept in A/B, and the editor's PAR switch. For v0.3.2: Extended and Range off by default and in older sessions, the extended controls changing nothing while EXT is off, bit-exact, EXT starting from every console switch position with the same sound sample for sample, the three measured curves kept exactly and the others ordered between and beyond them with the right slope, the 20 ms attack and the 0.4 and 0.8 s releases, Limit at 0.1 ms stable at 44.1 and 96 kHz, Range capping the reduction and ramping without a click, Range doing nothing with EXT off, Extended kept in A/B and one undo step, and the editor swapping the switches. For v0.3.3: Linked by default and in older sessions, SUM bit-exact with LINK for the same signal on both sides and reducing less for one side alone, DUAL leaving a quiet channel untouched, M/S matching LINK for pure mid and reducing a loud side without touching a quiet mid, every mode bit-exact with LINK on a mono track, an external stereo key driving each channel in DUAL, mode changes while playing staying click-free with and without colour (the test fails with the crossfade taken out), and the STEREO knob and A/B. For v0.3.4: Noise off by default and in older sessions with silence staying silent, its level within 0.2 dB on each side at 44.1, 48, and 96 kHz and at every oversampling setting, left and right uncorrelated with no DC, none with IN off and none after Auto Fade, a ramp in and out, the same samples on every render, and the NOISE lamp and A/B. For v0.3.5: Attack and Release at 10 ms and Auto by default and shown as text, every console and extended time reading back exactly, small turns giving new times in order with the marks where the switch had them and the release detent between 1.2 s and Auto, a 2 ms attack compressing between 1 and 3 ms, every v0.3.4 session switch position (console and extended) opening on the same time, older sessions through the host, presets saved before v0.3.5 loading with the same times and matching themselves for A/B, new presets holding the continuous times, the old switches no longer moving anything, the new knobs in undo, and the editor's continuous knobs. The whole suite has been run clean under AddressSanitizer and UndefinedBehaviorSanitizer, and the review tests under ThreadSanitizer with no data races reported; with the v0.2.0 session-load bug put back, ThreadSanitizer reports 65 races in the stress test, so the test does catch it. On Linux or Windows the same tests configure and run; the `.component` is not built there. `LindirGBusMeasure` writes the bench report and `LindirGBusScreenshot` the editor picture on any platform:

```bash
build/LindirGBusMeasure_artefacts/Release/LindirGBusMeasure docs/measurements.md
build/LindirGBusScreenshot_artefacts/Release/LindirGBusScreenshot docs/editor.png
```

## Install on a Mac

See [Install in Logic Pro, step by step](#install-in-logic-pro-step-by-step) above.

## Licence

The repository is public. Lindir G Bus is free software licensed under the GNU General Public License version 3, or any later version, for personal use. See [LICENSE](LICENSE).

Built with [JUCE](https://juce.com) 7.0.14-security, Copyright Raw Material Software Limited, used under the GNU GPL v3 with this project's source public. The JUCE 7 licence requires the "Made with JUCE" splash screen only for closed-source software under its free Personal and Educational licences, so this GPL build turns it off (`JUCE_DISPLAY_SPLASH_SCREEN=0`). Unit tests use [Catch2](https://github.com/catchorg/Catch2) v3.9.1, licensed under the Boost Software License 1.0.

This project is not affiliated with or endorsed by Solid State Logic or Universal Audio. SSL and the console names are trademarks of their owners and are used here only to describe the behaviour this plug-in follows. The code and panel artwork are original. Component values and measurements cited above are public facts about the hardware, credited to their sources; no schematic, panel artwork, or code from them is reproduced.
