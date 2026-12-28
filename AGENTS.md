# EqApoGui

Read `doc/ARCHITECTURE.md` before changing anything: it is the map of the code. Keep it in sync with the code: current structure and rationale only, no history, no implementation detail.

Read `doc/known_issues.md` before reviewing code or reporting a defect: it lists behavior that is accepted as it is, and defects that are already known. Remove an entry when it is fixed.

`doc/backlog.md` holds the planned work and the ideas for it.

`scripts/build_app.bat debug` builds the app; run it after changing any source. `scripts/build_tests.bat debug` and `scripts/run_tests.bat debug` build and run the tests. All need `QT_ROOT_DIR` (see "Building" in the README).

**Never run the app or a test against `C:/Program Files/EqualizerAPO/config`: it is the live configuration, and Equalizer APO applies every change at once.** Only `main.cpp` names that folder. Tests pass a temporary one to `EqApoConfig` or `MainWindow`. To try the app itself, build a copy of the sources with another folder in `main.cpp`.
