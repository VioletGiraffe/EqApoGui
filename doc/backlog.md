# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Response curve

An idea: low-pass and high-pass filters stretch the dB axis down to their far end, which squeezes the interesting part of the curve. The axis could have a lower limit.

## 2. Spectrum redesign

The spectrum is drawn behind the response curve in the profile editor, see `ARCHITECTURE.md`. What remains:
- Adjust the look after using it for a while. Everything about it is at the top of `FrequencyResponseWidget.cpp`.
- Decide after some use whether matching the scales should rather mean one shared dB axis down to about -90 dB. That would show the whole spectrum, but flatten the curve.
- Decide whether to remove the separate window.

**Cost of the calculation**, median and 95th percentile per update, one update every 33 ms (Release, one P-core): 0.5 and 0.6 ms at 48 kHz stereo, 2.1 and 2.4 ms at 192 kHz stereo, 1.7 and 2.0 ms at 48 kHz with 8 channels. No need for decimation.

**Open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold, level range.
