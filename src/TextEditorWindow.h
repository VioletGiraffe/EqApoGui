#pragma once

#include <QMainWindow>

class QCloseEvent;
class QString;
class TextFileEditor;

// Edits a file of the E-APO config folder as text.
// Has no parent window, so the main window can be closed without losing unsaved changes. The app then quits when the last editor is closed.
class TextEditorWindow final : public QMainWindow {
public:
	// Brings the window that already edits the file to the front, or opens a new one.
	// Returns null if the file can't be opened, after reporting that to the user in a dialog on top of dialogParent.
	static TextFileEditor* openFile(const QString& filePath, QWidget* dialogParent);

private:
	TextEditorWindow();

protected:
	void closeEvent(QCloseEvent* event) override;

private:
	TextFileEditor* _editor = nullptr;
};
