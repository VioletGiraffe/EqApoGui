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
| `Filter` | Filter classes behind `IFilter`, and the biquad math. |
| `FrequencyResponseWidget` | Draws the summed response of a profile's filters. |
| `ConfigFile` | Reading, hashing and saving a file, used for both kinds. |
| `spectrum/WasapiLoopbackCapture` | Captures what the default output device plays. Also reports that device's sample rate. |
| `spectrum/SpectrumAnalyzer`, `spectrum/SpectrumWidget` | Prototype of a real-time spectrum, see below. |

`3rdparty/kissfft` is the FFT library. Everything runs on the UI thread.

## `config.txt`

- `EqApoConfig` keeps the file as a list of raw lines and edits only the lines of the profile or preamp that changed. Lines it doesn't recognize, comments included, are saved as they were.
- With several `Preamp:` lines, the app controls the first active one, or the first one if none are active. If there is none, a commented-out one is added at the top, because a `Device:` or `Channel:` line above it would limit it to that device or channel.
- Active `Device:` and `Channel:` lines divide the profiles into sections, because E-APO applies the lines below them only to that device or channel. Selecting a profile turns off only the others in its section.
- Nothing is saved after a failed load, or when the file no longer matches the hash from the last load or save. In the second case `MainWindow` reloads the file and asks the user to repeat the change.
- Filling in the controls of `MainWindow` must not save. `loadConfig()` blocks their signals for that reason.
- A signal handler of a control must not show a message box or reload the controls directly, see the comment in `MainWindow::saveConfig()`.

## Profiles

- The parser follows E-APO's own rules, including its quirks, so that a line means the same in both programs. The references are `BiQuadFilterFactory.cpp`, `PreampFilterFactory.cpp` and `FilterEngine.cpp` in the E-APO sources (GitHub mirror: `mirror/equalizerapo`).
- Every line becomes an `IFilter`, in file order:
  - `PreampFilter`
  - `BiquadFilter`: all biquad types of E-APO. The width is kept in the form the file uses (Q, bandwidth, slope or none), because each form has its own rules in E-APO.
  - `CommentLine`
  - `UnsupportedFilter`: any other command; its text is kept. A profile with an active one is refused, because the drawn curve would be wrong. Placeholders without an effect (`Filter: ON None`) are allowed.
- Before saving, the editor compares the file with the hash from when it was opened. If the file was changed since, it asks whether to overwrite it.
- A disabled filter is saved as a commented-out line. `OFF` is read as disabled too; E-APO itself ignores such lines.
- `BiquadFilter::coefficients()` is a port of `BiQuad.cpp` and `BiQuadFilter.cpp` of E-APO. The coefficients depend on the sample rate, so the editor uses the rate of the default output device.

## Saving

`saveConfigFile()` writes a temporary file beside the target and renames it, so a failed save leaves the old file as it was. It retries for a moment, because a file can't be replaced while another program has it open.

## Spectrum (prototype)

A separate window, opened with the "Spectrum" button. `SpectrumWidget` reads captured audio on a timer into the ring buffer of `SpectrumAnalyzer`, which runs one FFT over the most recent samples and returns dBFS.

`SpectrumWidget` is temporary, and `SpectrumAnalyzer` is to be redesigned: several FFTs with different window lengths, long ones for bass resolution and short ones for a fast response in the treble. A single FFT has to trade one for the other. Open questions: the bands, whether the lower bands run on a decimated signal, and whether the spectrum is drawn behind the response curve in the editor.

## Build and release

- `scripts/build_app.bat` builds the app, `build_installer.bat` packages it with Inno Setup (`installer.iss`). Both get the Qt and MSVC environment from `scripts/build_env.bat`.
- CI builds the installer on every push. A pushed tag also publishes a release with it.
