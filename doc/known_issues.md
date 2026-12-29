# Known issues

For reviews: don't report anything listed here. Under "Accepted", an entry is a decision and stays. Under "Open", remove it when it is fixed.

## Accepted

- **Profiles with an active command the app can't draw are refused** (`GraphicEQ:`, `Convolution:`, `Device:` and so on, or any line with an inline expression). The curve would be silently wrong.
- **Changing a value of a filter or preamp rewrites its whole line in the app's own format.** The filter number, a trailing comment and values that E-APO ignores for the filter type are dropped, and `PEQ` and `Modal` become `PK`. Lines without a changed value keep their text.
- **Text after `#` in a filter or preamp line is not treated as a comment**, but parsed as part of the line, as in E-APO.
- **After an external change to `config.txt`, the user's last change in the app is discarded**, with a message. The folder is not watched: the check happens right before saving.
- **An external change can still be lost if it happens between that check and the save**, about 1 ms, or during the retries if the other program is still writing at that moment.
- **If `config.txt` is deleted while the app runs, saving shows an error** and does not create the file again.
- **Saving always writes Windows line endings.** Saving `config.txt` also adds a commented-out preamp line if there is none.
- **`Stage:` and `If:` lines in `config.txt` don't start a section.** Profiles separated only by them share one choice.
- **"Create new EQ" always adds the profile to the last section**, because it goes to the end of `config.txt`.
- **A section heading may not show every channel limit when device patterns overlap** (`Device: X`, then `Device: all`). Only the heading is affected.
- **If E-APO applies a profile to several devices with different sample rates, the response curve is right only for one of them**: the default output device, or else the first active one that the `Device:` line matches.
- **`SpectrumWidget` is not reviewed**, because it is temporary.

## Open

**Wrong result**
- Several active profiles in the same section are treated as one choice: only the last one appears selected, and selecting any profile in that section turns off the others. (`MainWindow::loadConfig`)
