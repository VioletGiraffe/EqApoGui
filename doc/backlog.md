# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Window tests

The parser, the filter math and `config.txt` are covered, see "Tests" in `ARCHITECTURE.md`. Still to cover in `MainWindow` and `ProfileEditorWindow`:
- One save per click.
- The messages after external changes.
- Refused profiles.
- Saving in the editor.

Constraints:
- Nothing may appear on the screen, and nothing may start Notepad.

## 2. Small bugs

See "Open" in `known_issues.md`. The refused harmless profiles are the most noticeable one.

An idea in the same area: low-pass and high-pass filters stretch the dB axis down to their far end, which squeezes the interesting part of the curve. The axis could have a lower limit.

## 3. Spectrum redesign

The current window is a prototype that works. Decided so far:
- Audio is captured continuously into a buffer. The FFT and the redraw run on a timer.
- Content above 20 kHz does not matter.
- For now, the spectrum is shown in a separate, temporary window.

**Several FFTs with different window lengths** are the main idea. On a logarithmic frequency axis, one FFT is too coarse in the bass and needlessly fine in the treble, and its window is a compromise: long enough to separate bass notes, but too long to follow fast treble. The window length alone sets both properties. A higher sample rate improves neither.

A starting point for the bands, not tried yet, at 48 kHz:

| Band | Window | Bin spacing | Bins per octave |
|---|---|---|---|
| 15-375 Hz | 683 ms | 1.5 Hz | 20 at 30 Hz |
| 375-1500 Hz | 171 ms | 5.9 Hz | 64 at 375 Hz |
| 1.5-20 kHz | 43 ms | 23 Hz | 64 at 1.5 kHz, 427 at 10 kHz |

The bin spacing is not the resolution: with the Blackman window, two equal tones must be about 2.4 bins apart to show as two.

**How to compute the bands**, to decide:
- Three FFT sizes (32768, 8192, 2048) over the same samples. No filters needed. Measure this first: the cost may already be low enough.
- Lower bands on a decimated signal (48 -> 12 -> 3 kHz), each with an FFT of 2048. Much less work, but it needs a low-pass filter before each step. The filters can be short, because each band shows only the lowest quarter of its frequency range: estimated 24 taps for 100 dB of attenuation. Weak attenuation would show loud midrange as false bass peaks. FIR filters fit better than IIR here, because the discarded samples don't have to be computed.

**Other open points:**
- Levels must match where two bands meet, and the bands react at different speeds: is that visible or annoying?
- Look: line or bars, smoothing over time and frequency, peak hold, level range.
- Drawing the spectrum behind the response curve in the profile editor, with the same frequency axis.
- Stereo is mixed to mono, so sound with opposite phase in the two channels disappears. Averaging the power of both channels would avoid that.
- Fixing the capture problems in `known_issues.md`: feed silence when no data arrives, use a larger capture buffer or read it more often, and follow a change of the output device.
