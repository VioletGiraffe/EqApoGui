# Known issues

For reviews: don't report anything listed here. Under "Accepted", an entry is a decision and stays. Under "Open", remove it when it is fixed.

## Accepted

- **Profiles with an active command the app can't draw are refused** (`GraphicEQ:`, `Convolution:`, `Device:` and so on). The curve would be silently wrong.
- **A trailing comment on a filter or preamp line is dropped when the profile is saved.** E-APO has no such comments: it parses the text after `#` as part of the line. The app does the same when loading, so the values match.
- **After an external change to `config.txt`, the user's last change in the app is discarded**, with a message. The folder is not watched: the check happens right before saving.
- **An external change can still be lost if it happens between that check and the save**, about 1 ms, or during the retries if the other program is still writing at that moment.
- **If `config.txt` is deleted while the app runs, saving shows an error** and does not create the file again.
- **Saving `config.txt` always writes Windows line endings**, and adds a commented-out preamp line if there is none.
- **`Stage:` and `If:` lines in `config.txt` don't start a section.** Profiles separated only by them share one choice.
- **"Create new EQ" always adds the profile to the last section**, because it goes to the end of `config.txt`.
- **A section heading may not show every channel limit when device patterns overlap** (`Device: X`, then `Device: all`). Only the heading is affected.
- **The spectrum code is not reviewed**, because it is a prototype.

## Open

**Wrong result**
- A profile that starts with a UTF-8 byte order mark is drawn wrong: E-APO ignores its first line, the app does not. Saving it drops the mark, so that line takes effect. (`ProfileParser::parseProfile`)
- Harmless profiles are refused: unused `OFF` filters with Q 0, and the header text of Room EQ Wizard exports. (`ProfileParser::parseLine`)
- Ticking a disabled unsupported filter does not work: an `OFF` one stays off, and a commented-out one makes the profile refuse to open next time. (`ProfileEditorWindow::createFilterWidget`)
- The response curve uses the sample rate of the default output device, even if E-APO runs on another device with a different rate. (`ProfileEditorWindow`)
- Several active profiles in the same section are treated as one choice: only the last one appears selected, and selecting any profile in that section turns off the others. (`MainWindow::loadConfig`)

**Minor**
- Saving a profile drops blank lines, changes the spacing after `#`, and garbles comments that are not UTF-8.
- Saving a profile rewrites its filter lines: numbers are dropped (`Filter 1:` becomes `Filter:`), `PEQ` and `Modal` become `PK`, and values that E-APO ignores for the filter type are dropped. (`BiquadFilter::toConfigLine`)
- Malformed numbers are accepted silently: a gain of `-3.0-` becomes 0 dB, while E-APO reads -3. (`ProfileParser::parseLine`)
- A bandwidth of zero (`BW Oct 0`) is drawn wrong for filter types with a default width: E-APO then uses the default as a bandwidth in octaves, the app uses it as Q. (`ProfileParser::parseLine`)
- "Create new EQ" leaves an empty profile file behind if `config.txt` disappears at that moment. (`EqApoConfig::createNewProfile`)
- Ticking or unticking the global preamp limits it to +-30 dB and rounds it to two decimals. (`MainWindow`)

**Spectrum**
- The display freezes when playback stops: Windows delivers no data then, and the last samples are analyzed again and again.
- Audio may be lost, not confirmed: the capture buffer holds 22 ms on the tested device, and it is read every 33 ms.
- The display stops when the output device is changed or unplugged, not confirmed: capturing stays on the old device. (`WasapiLoopbackCapture`)
