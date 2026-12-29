# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Small bugs

See "Open" in `known_issues.md`.

An idea in the same area: low-pass and high-pass filters stretch the dB axis down to their far end, which squeezes the interesting part of the curve. The axis could have a lower limit.

## 2. Spectrum redesign

The current window is a prototype that works. Decided so far:
- Audio is captured continuously into a buffer. The FFT and the redraw run on a timer.
- Content above 20 kHz does not matter.
- The goal is to draw the spectrum behind the response curve in the profile editor, with the same frequency axis. Until then, it is shown in a separate, temporary window.
- It is drawn as a line, not as bars. Each point shows the energy within 1/24 octave around it. The points are about 1/96 octave apart: one point per band makes the line angular, and a tone between two bands reads up to 3 dB too low.
- The energy of the left and right channels is added up after the FFT, so that sound with opposite phase in the two channels doesn't cancel. One complex FFT can compute both channels at once.
- The line rises at once and falls at an adjustable speed. The fall uses the real time between two updates.
- The app remembers these settings with `QSettings`. They are its first saved settings.

**Several FFTs with different window lengths** are the main idea. On a logarithmic frequency axis, one FFT is too coarse in the bass and needlessly fine in the treble, and its window is a compromise: long enough to separate bass notes, but too long to follow fast treble. The window length alone sets both properties. A higher sample rate improves neither.

A starting point for the bands, tried only in a mockup, at 48 kHz:

| Band | Window | Bin spacing | Bins per octave |
|---|---|---|---|
| 15-375 Hz | 683 ms | 1.5 Hz | 20 at 30 Hz |
| 375-1500 Hz | 171 ms | 5.9 Hz | 64 at 375 Hz |
| 1.5-20 kHz | 43 ms | 23 Hz | 64 at 1.5 kHz, 427 at 10 kHz |

The bin spacing is not the resolution: with the Blackman window, two equal tones must be about 2.4 bins apart to show as two.

**How to compute the bands**, to decide:
- Three FFT sizes (32768, 8192, 2048) over the same samples. No filters needed. Measure this first: the cost may already be low enough.
- Lower bands on a decimated signal (48 -> 12 -> 3 kHz), each with an FFT of 2048. Much less work, but it needs a low-pass filter before each step. The filters can be short, because each band shows only the lowest quarter of its frequency range: estimated 24 taps for 100 dB of attenuation. Weak attenuation would show loud midrange as false bass peaks. FIR filters fit better than IIR here, because the discarded samples don't have to be computed.

**Levels where two bands meet:** scaled so that a full-scale sine reads 0 dBFS, a tone has the same level in every band, but noise doesn't. A window 4 times longer has bins 4 times narrower, so each bin holds a quarter of the noise power: a step of about 6 dB. Adding up the power in equal fractions of an octave, as hardware analyzers do, gives both kinds of sound the same level in every band. The bands also need a crossfade (half an octave in the mockup): the windows cover different stretches of time, so they disagree while the sound changes, and a hard switch shows a false spike there.

**Suggested order of work**, not decided yet:
1. Calculation: the three FFTs directly on the audio first, tested with generated signals (levels of tones and noise, no steps between the bands).
2. Display, still in the temporary window, so that the look can be judged by eye.

**Other open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold, level range.
- Is the smoothing width adjustable too, or fixed at 1/24 octave?
