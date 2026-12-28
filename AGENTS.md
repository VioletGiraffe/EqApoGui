# EqApoGui

Read `doc/ARCHITECTURE.md` before changing anything: it is the map of the code. Keep it in sync with the code: current structure and rationale only, no history, no implementation detail.

Read `doc/known_issues.md` before reviewing code or reporting a defect: it lists behavior that is accepted as it is, and defects that are already known. Remove an entry when it is fixed.

`doc/backlog.md` holds the planned work and the ideas for it.

`scripts/build_app.bat debug` builds the app; run it after changing any source. It needs `QT_ROOT_DIR` (see "Building" in the README). There are no automated tests yet.

**Never run the app or a test against `C:/Program Files/EqualizerAPO/config`: it is the live configuration, and Equalizer APO applies every change at once.** The path is hard-coded in `EqApoConfig`, so test on a copy of the sources with that path replaced.
