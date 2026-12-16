# Lindir G Bus roadmap

Personal-use Audio Unit, the bus compressor beside Lindir EQ. Each stage is one pull request and one tagged release. Earlier tags stay where they are. New work lands in `Source/DSP`, `Source/UI`, and `Source/State`, and new parameters are appended so an older session still opens. The version in `CMakeLists.txt` is the version of the newest shipped stage below; a unit test checks that they match.

Shipped:

- v0.1.0 the compressor: threshold, stepped ratio, attack, and release with Auto, make-up, mix, sidechain high-pass, external key, bypass, a needle gain-reduction meter, input and output peak meters, unit tests, `auval` in CI, and a headless editor screenshot
- v0.2.0 the console model: a feedback detector solved implicitly, ratio-dependent threshold and knee fitted to a measured G384, the console's RC timing network with the stacked 43 ms / 5.1 s Auto release, make-up into the audio VCAs only, a 0–20 dB left-to-right meter, the auto-fade, a vertical console-style editor, a bench report against the hardware figures, and a Model switch so v0.1 sessions keep their sound
- v0.2.1 review fixes: session loads applied on the audio thread, state kept across buffer-size changes, Inf and NaN cannot latch the gain, 10 ms bypass and 30 ms model crossfades, a meter peak that survives between frames, the unused input and output meters removed, v0.1 sessions switch the model in one step, a ramped threshold, and CI on version tags
- v0.2.2 the bypass crossfade made realtime-safe: no allocation on the audio thread for blocks larger than the prepared size
- v0.2.3 the Audio Unit reports its real version to the host (it still said 0.2.1), the auto-fade keeps running while IN is off, as the console's fader does, and this roadmap brought up to date
- v0.2.4 oversampling, Off, 2x, or 4x, for the detector and the gain stage, with linear-phase filters and the latency reported to the host. Off by default
- v0.2.5 analog colour: the VCA and the console's input and output stages, set by a stepped Headroom control. Clean by default, which is bit-exact
- v0.2.6 a continuous sidechain high-pass, Off or 20 to 500 Hz, in place of the five steps; older sessions keep their step
- v0.3.0 undo and redo, A/B compare, and presets, in the same formats Lindir EQ uses
- v0.3.1 an output trim, −18 to +18 dB, and a parallel Mix mode that keeps the dry signal at full level; Mix moves to a new OUTPUT section
- v0.3.2 an Extended switch: 1.5:1, 3:1, 20:1, and limit ratios, a 20 ms attack, 0.4 and 0.8 s releases, and a Range control that caps the reduction. Off by default, so the console's switch positions stay as they are
- v0.3.3 stereo detection modes: the console's dominant link, summed, dual mono, and mid/side
- v0.3.4 an optional, very low console noise floor, off by default
- v0.3.5 attack and release turn smoothly, 0.1 to 30 ms and 0.1 to 1.2 s with Auto at the top, in place of the stepped switches, with the console's and the extended times marked on the knobs. Older sessions and presets keep the times their switches were on

Planned: nothing at the moment. Every upgrade from the December 2026 review is in, except two. The Bus+'s faster Auto release (50 ms / 6 s) is left out, because the console's own Auto here, 43 ms / 5.1 s, is already that fast. The dataset fit and the previews below need work outside the code.

Later, needing work outside the code:

- fit the fixed release constants and the meter mechanics to the G384 dataset's calibration bursts, if the 270 GB dataset can be worked through on a machine with room for it
- hosted audio previews: a synthetic drum bus and mix bus rendered through the installed Audio Unit, with gain-reduction checks, the same way Lindir EQ renders its previews

CI runs on version tags (and publishes that release) or when started by hand from the Actions tab. Ordinary pushes spend no Actions minutes.

Audio Unit only. No other plug-in formats.
