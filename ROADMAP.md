# Lindir G Bus roadmap

Personal-use Audio Unit, the bus compressor beside Lindir EQ. Each stage is one pull request and one tagged release. Earlier tags stay where they are. New work lands in `Source/DSP`, `Source/UI`, and `Source/State`, and new parameters are appended so an older session still opens.

Shipped:

- v0.1.0 the compressor: threshold, stepped ratio, attack, and release with Auto, make-up, mix, sidechain high-pass, external key, bypass, a needle gain-reduction meter, input and output peak meters, unit tests, `auval` in CI, and a headless editor screenshot

Planned:

- v0.1.1 hosted audio previews: a synthetic drum bus and mix bus rendered through the installed Audio Unit, with gain-reduction checks, the same way Lindir EQ renders its previews
- v0.2.0 analog character: an optional 2× oversampled colour stage after the gain cell (Clean by default, so v0.1 sessions sound the same), and a softer knee option at 2:1
- v0.2.1 auto-fade: the console's timed fade out and in, 1 to 60 s, on a button
- v0.3.0 undo and redo, A/B compare, and presets, sharing the formats Lindir EQ already uses
- v0.3.1 a gain-reduction history trace under the needle
- v0.4.0 optional mid/side detection and a detector listen switch

Audio Unit only. No other plug-in formats.
