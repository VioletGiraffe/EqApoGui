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
| `FrequencyResponseWidget` | Draws that response for a profile. |
| `ConfigFile` | Reading, hashing and saving a file and commenting out a line, used for both kinds. |
| `spectrum/WasapiLoopbackCapture` | Captures what the default output device plays. Fills in silence when nothing plays, and follows a change of the device. Also reports that device's sample rate. |
| `spectrum/SpectrumAnalyzer`, `spectrum/SpectrumWidget` | Prototype of a real-time spectrum, see below. |

`3rdparty/kissfft` is the FFT library. The app itself uses no code from the submodules. Everything runs on the UI thread.

## `config.txt`

- `EqApoConfig` keeps the file as a list of raw lines and edits only the lines of the profile or preamp that changed. Lines it doesn't recognize, comments included, are saved as they were.
- With several `Preamp:` lines, the app controls the first active one, or the first one if none are active. If there is none, a commented-out one is added at the top, because a `Device:` or `Channel:` line above it would limit it to that device or channel.
- Active `Device:` and `Channel:` lines divide the profiles into sections, because E-APO applies the lines below them only to that device or channel. Selecting a profile turns off only the others in its section.
- Nothing is saved after a failed load, or when the file no longer matches the hash from the last load or save. In the second case `MainWindow` reloads the file and asks the user to repeat the change.
- Filling in the controls of `MainWindow` must not save. `loadConfig()` blocks their signals for that reason.
- A signal handler of a control must not show a message box or reload the controls directly, see the comment in `MainWindow::saveConfig()`.

## Profiles

- The parser follows E-APO's own rules, including its quirks, so that a line means the same in both programs. The code is our own: E-APO is under the GPL, so look up its behavior, but don't copy its code. The references for the behavior are `BiQuadFilterFactory.cpp`, `PreampFilterFactory.cpp` and `FilterEngine.cpp` in the E-APO sources (GitHub mirror: `mirror/equalizerapo`).
- Every line becomes an `IFilter`, in file order:
  - `PreampFilter`
  - `BiquadFilter`: all biquad types of E-APO. The width is kept in the form the file uses (Q, bandwidth, slope or none), because each form has its own rules in E-APO.
  - `TextLine`: a line without an effect in E-APO, such as a comment, a title, an unused filter or a blank line.
- Every `IFilter` keeps the line it was loaded from. Saving writes that line again unless a value was changed; turning it on or off only changes the `#` or `OFF`.
- A profile with any other active line is refused, because the drawn curve would be wrong: an unsupported command, a filter with missing values, or an inline expression, which only E-APO can evaluate.
- Before saving, the editor compares the file with the hash from when it was opened. If the file was changed since, it asks whether to overwrite it.
- Disabling a filter comments its line out. `OFF` is read as disabled too; E-APO itself ignores such lines.
- `BiquadFilter::coefficients()` uses the formulas of the RBJ Audio EQ Cookbook, as E-APO does, with E-APO's default widths and corner frequencies. The coefficients depend on the sample rate, so the editor uses the rate of the default output device.

## Saving

`saveConfigFile()` writes a temporary file beside the target and renames it, so a failed save leaves the old file as it was. It retries for a moment, because a file can't be replaced while another program has it open.

## Spectrum (prototype)

A separate window, opened with the "Spectrum" button. `SpectrumWidget` reads captured audio on a timer into the ring buffer of `SpectrumAnalyzer`, which runs one FFT over the most recent samples and returns dBFS.

`SpectrumWidget` is temporary, and `SpectrumAnalyzer` is to be redesigned, see `backlog.md`.

## Tests

`tests/` is a separate program with all the app's code except `main.cpp`; both projects get the file list from `src/src.pri`. It uses Catch2, which comes with the `cpp-template-utils` submodule.
- Every test works in its own temporary folder. `EqApoConfig` and `MainWindow` have no default for the config folder, so that a test can't use the real one by accident: only `main.cpp` names it.
- `tests/fixtures/eapo_responses.txt` holds made-up profiles and the responses that E-APO's own code computed for them. E-APO's code itself can't be in the repository because of its license.
- The window tests use Qt's offscreen platform, so nothing appears on the screen, and close the message boxes themselves. They must not use "Create new EQ", "Edit config.txt", "Open in Notepad" or "Open config folder", which start other programs.
- An assertion failure ends the test run with an error instead of opening a dialog box.

## Build and release

- `scripts/build_app.bat` builds the app, `build_installer.bat` packages it with Inno Setup (`installer.iss`). Both get the Qt and MSVC environment from `scripts/build_env.bat`.
- `scripts/build_tests.bat` and `scripts/run_tests.bat` build and run the tests.
- CI runs the tests in Debug and Release and builds the installer on every push. A pushed tag also publishes a release with it.
