# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Response curve

An idea: low-pass and high-pass filters stretch the dB axis down to their far end, which squeezes the interesting part of the curve. The axis could have a lower limit.

## 2. Spectrum redesign

The capture, the calculation and the settings are done, see `ARCHITECTURE.md`. What remains is the goal: to draw the spectrum behind the response curve in the profile editor, with the same frequency axis. Until then, it is shown in a separate, temporary window.

**Cost of the calculation**, median and 95th percentile per update, one update every 33 ms (Release, one P-core): 0.5 and 0.6 ms at 48 kHz stereo, 2.1 and 2.4 ms at 192 kHz stereo, 1.7 and 2.0 ms at 48 kHz with 8 channels. No need for decimation.

**Open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold, level range.
- Where the controls for the fall speed and the smoothing go in the profile editor.
