#include "TextEditorWindow.h"
#include "ConfigFile.h"

#include "textfileeditor.h"
#include "textfileformat.h"
#include "widgets/clightningfastviewer.h"
#include "widgets/cpersistenceenabler.h"
#include "widgets/widgetutils.h"

#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>

#include <Windows.h>

// Like E-APO, treats text that isn't valid UTF-8 as ANSI. E-APO decides that for each line, this function for the whole file.
// Empty if the editor can find out the encoding by itself, or has to ask the user.
static QString encodingForEditor(const QString& filePath)
{
	const auto contents = readConfigFile(filePath);
	if (!contents || decodeTextFile(*contents))
		return {};

	// Both are the ANSI encoding. The editor shows the name to the user, so the generic one is only for a Qt that can't convert the other.
	for (const QString& encoding : { "Windows-" + QString::number(::GetACP()), QString{ "Locale" } })
	{
		if (decodeTextFile(*contents, encoding))
			return encoding;
	}
	return {};
}

static bool isSameFile(const QFileInfo& a, const QFileInfo& b)
{
	// QFileInfo can only compare files that exist
	return a.exists() && b.exists() ? a == b : a.absoluteFilePath().compare(b.absoluteFilePath(), Qt::CaseInsensitive) == 0;
}

TextFileEditor* TextEditorWindow::openFile(const QString& filePath, QWidget* dialogParent)
{
	const QFileInfo file{ filePath };
	for (TextEditorWindow* window : WidgetUtils::findTopLevelWindows<TextEditorWindow>())
	{
		if (isSameFile(QFileInfo{ window->_editor->filePath() }, file))
		{
			WidgetUtils::bringWindowToFront(window);
			return window->_editor;
		}
	}

	auto* window = new TextEditorWindow;
	if (!window->_editor->open(filePath, dialogParent, encodingForEditor(filePath)))
	{
		delete window;
		return nullptr;
	}

	window->setWindowTitle(file.fileName() + "[*] - " + QDir::toNativeSeparators(file.absolutePath())); // Qt replaces [*] with the mark for unsaved changes
	window->show();
	return window->_editor;
}

TextEditorWindow::TextEditorWindow() : _editor(new TextFileEditor("textEditor"))
{
	setAttribute(Qt::WA_DeleteOnClose);
	setCentralWidget(_editor);
	_editor->setEditorFont(CLightningFastViewerWidget::preferredFixedFont(font()));
	_editor->setFocus();
	connect(_editor, &TextFileEditor::modificationChanged, this, &QWidget::setWindowModified);

	QMenu* fileMenu = menuBar()->addMenu("&File");
	fileMenu->addActions(_editor->fileActions());
	fileMenu->addSeparator();
	fileMenu->addAction("&Close", QKeySequence::Close, this, &QWidget::close);
	menuBar()->addMenu("&Edit")->addActions(_editor->editActions());
	menuBar()->addMenu("&View")->addActions(_editor->viewActions());

	enablePersistence(this, "textEditor/window", CPersistenceEnabler::Delayed{ true }, CPersistenceEnabler::SetDefaultSize{ true },
		CPersistenceEnabler::PersistViewHeaders{ true }, CPersistenceEnabler::Cascade{ true });
}

void TextEditorWindow::closeEvent(QCloseEvent* event)
{
	if (_editor->resolveUnsavedChanges())
		QMainWindow::closeEvent(event);
	else
		event->ignore();
}
