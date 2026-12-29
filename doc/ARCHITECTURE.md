# Architecture

A Qt Widgets GUI for Equalizer APO (E-APO below). It edits the text files in E-APO's config folder and has no other connection to it: E-APO watches that folder and reloads the configuration by itself.

There are two kinds of files, with separate code for each:
- **`config.txt`**, the main configuration. The app turns its `Include:` lines (one per profile) and one `Preamp:` line on and off by commenting them out.
- **Profiles**, the included files, each a list of filters.

## Source map

| Files in `src/` | Responsibility |
|---|---|
| `MainWindow` | Main window: profile list, search, global preamp. Every change is saved immediately. |
| `EqApoConfig` | Model of `config.txt`: load, edit, save, add a profile. |
| `ProfileEditorWindow` | Editor of one profile. Saves only on request. |
| `ProfileParser` | Profile text to filter objects and back. Also parses the `Preamp:` line for `EqApoConfig`. |
| `Filter` | Filter classes behind `IFilter`, the biquad math, and the summed response of a list of filters. |
| `FrequencyResponseWidget` | Draws that response for a profile, and the spectrum behind it. |
| `ConfigFile` | Reading, hashing and saving a file, commenting out a line, and finding out the encoding for the text editor, used for both kinds. |
| `OutputDevice` | Access to the output devices of Windows: the default one, and the sample rate of the one that a `Device:` line selects. |
| `syntax/equalizer-apo.xml` | Syntax highlighting of the text editor for both kinds of files, a definition in the format of KDE's library. |
| `spectrum/WasapiLoopbackCapture` | Captures what the default output device plays. Fills in silence when nothing plays, and follows a change of the device. |
| `spectrum/SpectrumAnalyzer` | Calculates the spectrum of the most recent audio, see below. |
| `spectrum/SpectrumSource` | Combines capture and analysis for a display: the current levels, with their fall over time. |
| `spectrum/SpectrumControls` | Sliders for the fall speed and the smoothing, and their saved values. |

Everything runs on the UI thread.

Libraries:
- `3rdparty/kissfft`: FFT.
- `qtutils` (submodule): saving and restoring window sizes and layouts, and the About dialog.
- `code-editor` (submodule): text editor window for `config.txt` and the profiles. It contains KDE's syntax-highlighting library.
- `cpputils` and `cpp-template-utils` (submodules): needed by the other two. The tests also use Catch2 from the second one.

The About dialog credits Qt and the third-party libraries, so a new one must be added to `MainWindow::showAboutDialog()`. The installer deliberately ships no license text for Qt.

## `config.txt`

- `EqApoConfig` keeps the file as a list of raw lines and edits only the lines of the profile or preamp that changed. Lines it doesn't recognize, comments included, are saved as they were.
- With several `Preamp:` lines, the app controls the first active one, or the first one if none are active. If there is none, a commented-out one is added at the top, because a `Device:` or `Channel:` line above it would limit it to that device or channel.
- Active `Device:` and `Channel:` lines divide the profiles into sections, because E-APO applies the lines below them only to that device or channel. Selecting a profile turns off only the others in its section, and none if Ctrl is held: E-APO applies all active profiles, so several can be combined.
- Nothing is saved after a failed load, or when the file no longer matches the hash from the last load or save. In the second case `MainWindow` reloads the file and asks the user to repeat the change.
- `MainWindow` also reloads the file when it is saved in the built-in text editor.
- Filling in the controls of `MainWindow` must not save. `loadConfig()` blocks their signals for that reason.
- A signal handler of a control must not show a message box or reload the controls directly, see the comment in `MainWindow::saveConfig()`.

## Profiles

- The parser follows E-APO's own rules, including its quirks, so that a line means the same in both programs. The code is our own: E-APO is under the GPL, so look up its behavior, but don't copy its code. The references for the behavior are `BiQuadFilterFactory.cpp`, `PreampFilterFactory.cpp` and `FilterEngine.cpp` in the E-APO sources (GitHub mirror: `mirror/equalizerapo`).
- Every line becomes an `IFilter`, in file order:
  - `PreampFilter`
  - `BiquadFilter`: all biquad types of E-APO. The width is kept in the form the file uses (Q, bandwidth, slope or none), because each form has its own rules in E-APO.
  - `TextLine`: a line without an effect in E-APO, such as a comment, a title, an unused filter or a blank line.
- The syntax highlighting has the same rules once more, as regular expressions: the text editor shows lines without an effect in gray or without colors. A test compares both.
- Every `IFilter` keeps the line it was loaded from. Saving writes that line again unless a value was changed; turning it on or off only changes the `#` or `OFF`.
- A profile with any other active line is refused, because the drawn curve would be wrong: an unsupported command, a filter with missing values, or an inline expression, which only E-APO can evaluate.
- In the editor, the filter list is a dock widget and the plot is the central widget. So the list can be on any side of the plot or in its own window, and the plot gets the extra space when the window grows. `enablePersistence()` from `qtutils` saves and restores the layout and the window size.
- "Save" closes the editor, "Apply" keeps it open.
- Before saving, the editor compares the file with the hash from when it was last loaded or saved. If the file was changed since, it asks whether to overwrite it.
- Disabling a filter comments its line out. `OFF` is read as disabled too; E-APO itself ignores such lines.
- `BiquadFilter::coefficients()` uses the formulas of the RBJ Audio EQ Cookbook, as E-APO does, with E-APO's default widths and corner frequencies. The coefficients depend on the sample rate, so the editor uses the rate of the default output device, or of the device that the `Device:` line above the profile selects.

## Saving

`saveConfigFile()` writes a temporary file beside the target and renames it, so a failed save leaves the old file as it was. It retries for a moment, because a file can't be replaced while another program has it open.

The text editor saves by itself in `code-editor`, with retries too. It keeps the encoding and the line endings of the file.

## Spectrum

The profile editor draws the spectrum of the playing audio behind the response curve. It updates its `SpectrumSource` on a timer and passes the levels to `FrequencyResponseWidget`. The source puts the captured audio into the ring buffer of `SpectrumAnalyzer`. A level rises at once and falls at a constant speed. All settings are saved with `QSettings`.

The captured audio includes the effect of E-APO: measured on one device, where E-APO is installed as SFX/EFX. Unsaved changes in the editor are not in it. The spectrum always shows the default output device, even if the `Device:` line above the profile selects another one.

The frequency axis of the response curve and of the spectrum always goes from 15 Hz to 24 kHz. Both lines end at half the sample rate: above it, there is no sound, and the filter formulas only return a mirror image.

`FrequencyResponseWidget` draws the spectrum over the full height of the plot, with a dB scale of its own and without numbers. The scale of the curve would not work for it: that covers 6 to about 30 dB, music much more.

`SpectrumAnalyzer` runs three FFTs of different lengths over the most recent audio, each for one part of the frequency axis:

| Part | Window at 48 kHz | Bin spacing |
|---|---|---|
| 15-375 Hz | 683 ms | 1.5 Hz |
| 375-1500 Hz | 171 ms | 5.9 Hz |
| 1.5-24 kHz | 43 ms | 23 Hz |

- **Why several:** on a logarithmic axis, one FFT is too coarse in the bass and needlessly fine in the treble, and its window is a compromise: long enough to separate bass notes, but too long to follow fast treble. The window length alone sets both properties. A higher sample rate improves neither, so the FFT sizes grow with the sample rate.
- **Points:** each point is the energy within a fraction of an octave around it. The level of a single FFT bin would show noise about 6 dB lower in a window 4 times longer. The points are closer together than the range they cover: otherwise a tone between two points reads up to 3 dB too low.
- **Crossfade:** the windows cover different stretches of time, so they disagree while the sound changes. The parts fade into each other to avoid a false spike there.
- **Channels** are combined by energy after the FFT, so sound with opposite phase in two channels doesn't cancel. One complex FFT analyzes two channels at once.
- **Resolution:** two equal tones must be about 2.4 bins apart to show as two.
- **Bass:** the FFT spreads a tone over a few bins. Below about 130 Hz that is wider than the usual 1/24 octave, so each point covers at least 2.5 bins there. Tones then have the right level, but noise reads higher than in the rest of the spectrum: about 6 dB at 30 Hz. The same spreading costs a tone up to 1 dB just above 375 and 1500 Hz. That is not corrected, because it would make a step in the noise there.

## Tests

`tests/` is a separate program with all the app's code except `main.cpp`; both projects get the file list and the libraries from `src/src.pri`. It uses Catch2, which comes with the `cpp-template-utils` submodule.
- `QSettings` writes to a temporary folder instead of the registry.
- Every test works in its own temporary folder. `EqApoConfig` and `MainWindow` have no default for the config folder, so that a test can't use the real one by accident: only `main.cpp` names it.
- `tests/fixtures/eapo_responses.txt` holds made-up profiles and the responses that E-APO's own code computed for them. E-APO's code itself can't be in the repository because of its license.
- The window tests use Qt's offscreen platform, so nothing appears on the screen, and close the message boxes themselves. They must not use "Open config folder", which starts another program.
- An assertion failure ends the test run with an error instead of opening a dialog box.

## Build and release

- `EqApoGui.pro` contains the app (`src/src.pro`), the tests and the submodules, which become static libraries. The layout of the folders is given by the submodules: their project files include `global.pri` from the root, find each other beside it, and write the libraries to `bin/<config>`.
- `scripts/build_app.bat` builds the app, `build_installer.bat` packages it with Inno Setup (`installer.iss`). Both get the Qt and MSVC environment from `scripts/build_env.bat`.
- `scripts/build_tests.bat` and `scripts/run_tests.bat` build and run the tests.
- `src/res/app-icon.ico` is the icon of the exe and the installer. The windows and the About dialog take it from the exe. It is generated from two drawings, `app-icon-small.svg` for the sizes up to 20 px and `app-icon.svg` for the rest: `python qtutils/scripts/svg_to_icons.py src/res/app-icon.svg src/res/app-icon.ico src/res/app-icon-small.svg`. The app itself can't show SVG files, because the installer leaves out Qt's SVG support.
- The version is edited in `src/version.h` only. `src/src.pro` takes it from there for the exe's properties, and `installer.iss` takes it from the exe.
- CI runs the tests in Debug and Release and builds the installer on every push. For a pushed tag, it also creates a draft release with the installer and a changelog, to be published by hand.
