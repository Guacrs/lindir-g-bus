# Lindir G Bus roadmap

Personal-use Audio Unit, the bus compressor beside Lindir EQ. Each stage is one pull request and one tagged release. Earlier tags stay where they are. New work lands in `Source/DSP`, `Source/UI`, and `Source/State`, and new parameters are appended so an older session still opens.

Shipped:

- v0.1.0 the compressor: threshold, stepped ratio, attack, and release with Auto, make-up, mix, sidechain high-pass, external key, bypass, a needle gain-reduction meter, input and output peak meters, unit tests, `auval` in CI, and a headless editor screenshot
- v0.2.0 the console model: a feedback detector solved implicitly, ratio-dependent threshold and knee fitted to a measured G384, the console's RC timing network with the stacked 43 ms / 5.1 s Auto release, make-up into the audio VCAs only, a 0–20 dB left-to-right meter, the auto-fade, a vertical console-style editor, a bench report against the hardware figures, and a Model switch so v0.1 sessions keep their sound

Planned:

- v0.2.1 fit the fixed release constants and the meter mechanics to the G384 dataset's calibration bursts, if the 270 GB dataset can be worked through on a machine with room for it
- v0.2.2 an optional gain-cell colour from measured VCA harmonics, off by default
- v0.2.3 hosted audio previews: a synthetic drum bus and mix bus rendered through the installed Audio Unit, with gain-reduction checks, the same way Lindir EQ renders its previews
- v0.3.0 undo and redo, A/B compare, and presets, sharing the formats Lindir EQ already uses

CI runs only when started by hand from the Actions tab, so pushes spend no Actions minutes.

Audio Unit only. No other plug-in formats.
