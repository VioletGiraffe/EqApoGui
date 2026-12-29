# Backlog

Planned work, in the intended order. Defects are not repeated here: they are under "Open" in `known_issues.md`. Remove a section when it is done.

## 1. Spectrum

The spectrum is drawn behind the response curve in the profile editor, see `ARCHITECTURE.md`. What remains:
- Adjust the look after using it for a while. Everything about it is at the top of `FrequencyResponseWidget.cpp`.

**Cost of the calculation**, median and 95th percentile per update, one update every 33 ms (Release, one P-core): 0.5 and 0.6 ms at 48 kHz stereo, 2.1 and 2.4 ms at 192 kHz stereo, 1.7 and 2.0 ms at 48 kHz with 8 channels. No need for decimation.

**Open points:**
- The bands react at different speeds: is that visible or annoying?
- Look: peak hold.

## 2. App icon

The app has none yet. The text editor window inherits it, so it should not get the SVG icon of `code-editor`: the installer leaves out Qt's SVG support.

## 3. About dialog

It attributes the author, Qt and the other libraries. The installer deliberately ships no license text for Qt.
