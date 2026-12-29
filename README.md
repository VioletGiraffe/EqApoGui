# Equalizer APO Profile Manager

A lightweight desktop application for managing Equalizer APO (E-APO) configuration. It complements the official **Equalizer APO Configurator** by providing fast profile switching, streamlined profile creation, and a clear overview of all available configuration files. It does **not** replace the official GUI; both can be used side-by-side.

## Features
- Displays all profiles included in the current E-APO config (config.txt file).
- Allows enabling one profile and switching between them in a single click. If the config has `Device:` or `Channel:` lines, every such section has its own active profile.
- Combines several profiles with Ctrl+click: E-APO applies all active ones.
- Shows the spectrum of what is playing behind the response curve while you edit a profile. You can drag the filter list to any side of the plot or out of the window.
- Allows quick adjustment for the global preamp. 
- Immediately applies changes when you make them.
- Lets you create a new EQ profile with a single click.
- Has a built-in text editor with syntax highlighting for `config.txt` and the profiles.

<img width="512" height="752" alt="image" src="https://github.com/user-attachments/assets/c9c0d8a0-15de-41cd-8e40-f4a60ec6268a" />


## Building
Requires Qt 6 (msvc2022_64) and Visual Studio with the C++ toolset. Set `QT_ROOT_DIR` to the Qt kit folder, the one with `bin\qmake.exe`, either as an environment variable or in `scripts\local-env.bat` (ignored by git). Get the git submodules with `git submodule update --init`.
- `scripts\build_app.bat [debug]` builds the app into `bin\release` or `bin\debug` and regenerates the Visual Studio solution, `EqApoGui.sln`. Run it after adding or removing source files.
- `scripts\build_tests.bat [debug]` builds the tests, and `scripts\run_tests.bat [debug]` runs them.
- `build_installer.bat` builds the app and the installer. It also needs Inno Setup 6.
