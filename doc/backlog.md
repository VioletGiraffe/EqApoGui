# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Automated tests

To cover:
- **Parser and filter math against E-APO's own code**: every filter type, all ways to give the width, E-APO's number formats, and saving and loading again without a change in the sound.
- **`config.txt`**: lines are kept byte for byte, failed loads, external changes, sections, new profiles.
- **Windows**: the messages after external changes, one save per click, refused profiles, saving in the editor.

Constraints:
- Test profiles are made up, never the user's own.
- `EqApoConfig` has a hard-coded folder, so it needs a way to use another one in tests.
- Assertions must fail the test instead of opening a dialog box, and nothing may start Notepad.
- CI has to run them.

To decide:
- **How to use E-APO's code.** It is GPL (version 2 or later), and this project is Apache 2.0. The options are to download it when the tests are built, or to store only the results it produced.
- The test framework. GoodGit uses Catch2.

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
