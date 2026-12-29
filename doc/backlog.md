# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Small bugs

See "Open" in `known_issues.md`.

An idea in the same area: low-pass and high-pass filters stretch the dB axis down to their far end, which squeezes the interesting part of the curve. The axis could have a lower limit.

## 2. Spectrum redesign

The capture and the calculation are done, see `ARCHITECTURE.md`. The window is still the prototype. Decided so far:
- The goal is to draw the spectrum behind the response curve in the profile editor, with the same frequency axis. Until then, it is shown in a separate, temporary window.
- It is drawn as a line, not as bars, with a smoothing of 1/24 octave.
- The line rises at once and falls at an adjustable speed. The fall uses the real time between two updates.
- The app remembers these settings with `QSettings`. They are its first saved settings.

**Cost of the calculation**, median and 95th percentile per update, one update every 33 ms (Release, one P-core): 0.5 and 0.6 ms at 48 kHz stereo, 2.1 and 2.4 ms at 192 kHz stereo, 1.7 and 2.0 ms at 48 kHz with 8 channels. No need for decimation.

**Open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold, level range.
- Is the smoothing width adjustable too, or fixed at 1/24 octave?
