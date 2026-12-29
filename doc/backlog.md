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

**If the calculation turns out too slow** (not measured yet): the lower bands can use a decimated signal (48 -> 12 -> 3 kHz), each with an FFT of 2048. It needs a low-pass filter before each step. The filters can be short, because each band shows only the lowest quarter of its frequency range: estimated 24 taps for 100 dB of attenuation. Weak attenuation would show loud midrange as false bass peaks. FIR filters fit better than IIR here, because the discarded samples don't have to be computed.

**Open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold, level range.
- Bass tones read too low at 1/24 octave, because the FFT spreads them wider than that: 5.7 dB at 30 Hz, 2 dB at 60 Hz, below 1 dB from 100 Hz. Wider smoothing in the bass would fix that, but show bass noise higher.
- Is the smoothing width adjustable too, or fixed at 1/24 octave?
