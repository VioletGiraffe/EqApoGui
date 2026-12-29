#include "testutils.h"

#include "MainWindow.h"
#include "ProfileEditorWindow.h"
#include "spectrum/SpectrumControls.h"

#include "texteditorwindow.h"
#include "textfileeditor.h"
#include "textfileformat.h"
#include "widgets/widgetutils.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QLayout>
#include <QMainWindow>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QStringList>
#include <QTest>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

namespace {

void processEvents()
{
	QApplication::processEvents();
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); // processEvents() leaves these to an event loop, and there is none
}

// Closes every dialog that opens, because an open one would block the test. Remembers the text of a message box and the title of any other dialog.
class MessageBoxCloser final : public QObject {
public:
	MessageBoxCloser() { qApp->installEventFilter(this); }

	QString answer; // The text of the button to click in a message box. Empty: the default button.

	// The messages since the last call
	[[nodiscard]] QStringList takeMessages()
	{
		processEvents(); // MainWindow queues its messages
		return std::exchange(_messages, {});
	}

private:
	bool eventFilter(QObject* object, QEvent* event) override
	{
		auto* dialog = event->type() == QEvent::Show ? qobject_cast<QDialog*>(object) : nullptr;
		if (!dialog)
			return false;

		auto* box = qobject_cast<QMessageBox*>(dialog);
		_messages << (box ? box->text() : dialog->windowTitle());
		// Queued: the dialog isn't ready to be closed until its own event loop runs
		QMetaObject::invokeMethod(dialog, [this, dialog, box] {
			if (!box)
				return dialog->reject();

			const auto buttons = box->buttons();
			const auto answerButton = std::ranges::find(buttons, answer, &QAbstractButton::text);
			QAbstractButton* button = answerButton != buttons.end() ? *answerButton : box->defaultButton();
			if (!button)
				button = box->button(QMessageBox::Ok);
			button->click();
		}, Qt::QueuedConnection);
		return false;
	}

	QStringList _messages;
};

// Counts how many times a file in the folder was replaced, which is how the app saves
class SaveCounter {
public:
	explicit SaveCounter(const ConfigFolder& folder) : _folder(folder)
	{
		_directory = ::CreateFileW(reinterpret_cast<const wchar_t*>(folder.path().utf16()), FILE_LIST_DIRECTORY,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
		REQUIRE(_directory != INVALID_HANDLE_VALUE);
		requestChanges();
	}

	~SaveCounter()
	{
		// The buffer must outlive the pending request
		::CancelIoEx(_directory, &_request);
		DWORD size = 0;
		::GetOverlappedResult(_directory, &_request, &size, TRUE);
		::CloseHandle(_directory);
	}

	SaveCounter(const SaveCounter&) = delete;
	SaveCounter& operator=(const SaveCounter&) = delete;

	// The number of saves since the last call
	[[nodiscard]] int takeCount()
	{
		processEvents(); // The app may have queued a save

		// The changes are reported in order, so all saves are counted once the change made here is reported
		const QString markerName = QString("marker%1").arg(++_markerIndex);
		_folder.write(markerName, {});

		int count = 0;
		for (bool markerFound = false; !markerFound; )
		{
			DWORD size = 0;
			REQUIRE(::GetOverlappedResultEx(_directory, &_request, &size, 5000, FALSE));
			REQUIRE(size > 0); // 0: too many changes for the buffer
			for (const BYTE* position = _buffer; ; )
			{
				const auto* change = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(position);
				const auto name = QString::fromWCharArray(change->FileName, change->FileNameLength / sizeof(wchar_t));
				if (change->Action == FILE_ACTION_RENAMED_NEW_NAME)
					++count;
				else if (name == markerName)
					markerFound = true;

				if (change->NextEntryOffset == 0)
					break;
				position += change->NextEntryOffset;
			}
			requestChanges();
		}
		return count;
	}

private:
	void requestChanges()
	{
		_request = {};
		REQUIRE(::ReadDirectoryChangesW(_directory, _buffer, sizeof(_buffer), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME, nullptr, &_request, nullptr));
	}

	const ConfigFolder& _folder;
	HANDLE _directory = INVALID_HANDLE_VALUE;
	OVERLAPPED _request{};
	alignas(DWORD) BYTE _buffer[16384];
	int _markerIndex = 0;
};

void clickPushButton(const QWidget& window, const QString& text)
{
	for (QPushButton* button : window.findChildren<QPushButton*>())
	{
		if (button->text() == text)
		{
			button->click();
			processEvents();
			return;
		}
	}
	FAIL("No button " << text.toStdString());
}

// In the order of the list
[[nodiscard]] std::vector<QRadioButton*> profileButtons(const MainWindow& window)
{
	const QLayout* layout = window.findChild<QScrollArea*>()->widget()->layout();
	std::vector<QRadioButton*> buttons;
	for (int i = 0; i < layout->count(); ++i)
	{
		if (auto* button = qobject_cast<QRadioButton*>(layout->itemAt(i)->widget()))
			buttons.push_back(button);
	}
	return buttons;
}

// The names in the list, with a "+" in front of the selected ones
[[nodiscard]] QStringList shownProfiles(const MainWindow& window)
{
	QStringList names;
	for (const QRadioButton* button : profileButtons(window))
		names << (button->isChecked() ? "+" : "") + button->text();
	return names;
}

[[nodiscard]] QCheckBox& preampCheckBox(const MainWindow& window)
{
	return *window.findChild<QCheckBox*>();
}

[[nodiscard]] QDoubleSpinBox& preampSpinBox(const MainWindow& window)
{
	return *window.findChild<QDoubleSpinBox*>();
}

const QByteArray ThreeProfiles =
	"Preamp: -5 dB\r\n"
	"#Include: a.txt\r\n"
	"Include: b.txt\r\n"
	"#Include: c.txt\r\n";

const QByteArray ProfileContents =
	"Preamp: -3 dB\r\n"
	"Filter: ON PK Fc 1000 Hz Gain 4 dB Q 1.5\r\n";

// Null if no editor is open
[[nodiscard]] QMainWindow* openedEditor(const QWidget& parent)
{
	return parent.findChild<QMainWindow*>();
}

[[nodiscard]] std::vector<TextEditorWindow*> textEditors()
{
	return WidgetUtils::findTopLevelWindows<TextEditorWindow>();
}

TextEditorWindow* openTextEditor(const QString& filePath)
{
	return TextEditorWindow::openFile(filePath, nullptr, { .settingsRootKey = "textEditor" });
}

// Deletes the text editors at the end of a test: they have no parent, and closing one with unsaved changes would open a dialog
class TextEditorCloser {
public:
	TextEditorCloser() = default;
	~TextEditorCloser() { qDeleteAll(textEditors()); }

	TextEditorCloser(const TextEditorCloser&) = delete;
	TextEditorCloser& operator=(const TextEditorCloser&) = delete;
};

void triggerAction(const QMainWindow& window, const QString& text)
{
	const auto actions = window.findChildren<QAction*>();
	const auto action = std::ranges::find(actions, text, &QAction::text);
	REQUIRE(action != actions.end());
	(*action)->trigger();
	processEvents();
}

void saveInTextEditor(const TextEditorWindow& window)
{
	triggerAction(window, "&Save");
}

}

TEST_CASE("Loading config.txt into the main window doesn't save it", "[window]")
{
	const ConfigFolder folder;
	const QByteArray config = "Include: a.txt\nInclude: b.txt\n#Include: c.txt"; // Saving would change it: line endings and a preamp line
	folder.write("config.txt", config);
	SaveCounter saves{ folder };
	MessageBoxCloser messageBoxes;

	MainWindow window{ folder.path() };
	window.show();
	clickPushButton(window, "Reload from disk");
	CHECK(profileButtons(window).size() == 3);

	folder.write("config.txt", ThreeProfiles);
	clickPushButton(window, "Reload from disk");
	CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });
	CHECK(preampSpinBox(window).value() == -5.0);
	CHECK(preampCheckBox(window).isChecked());

	CHECK(folder.read("config.txt") == ThreeProfiles);
	CHECK(saves.takeCount() == 0);
	CHECK(messageBoxes.takeMessages().isEmpty());
}

TEST_CASE("Selecting a profile saves once", "[window]")
{
	const ConfigFolder folder;
	MessageBoxCloser messageBoxes;

	SECTION("The previous profile is turned off")
	{
		folder.write("config.txt", ThreeProfiles);
		MainWindow window{ folder.path() };
		SaveCounter saves{ folder };

		profileButtons(window)[0]->click();
		CHECK(saves.takeCount() == 1);
		CHECK(shownProfiles(window) == QStringList{ "+a", "b", "c" });
		CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\nInclude: a.txt\r\n#Include: b.txt\r\n#Include: c.txt\r\n");

		profileButtons(window)[0]->click(); // The selected profile can be turned off
		CHECK(saves.takeCount() == 1);
		CHECK(shownProfiles(window) == QStringList{ "a", "b", "c" });
		CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\n#Include: a.txt\r\n#Include: b.txt\r\n#Include: c.txt\r\n");
	}

	SECTION("Other sections keep theirs")
	{
		folder.write("config.txt", "Preamp: 0 dB\r\nDevice: X\r\nInclude: a.txt\r\n#Include: b.txt\r\nDevice: Y\r\nInclude: a.txt\r\n#Include: b.txt\r\n");
		MainWindow window{ folder.path() };
		SaveCounter saves{ folder };

		profileButtons(window)[3]->click();
		CHECK(saves.takeCount() == 1);
		CHECK(shownProfiles(window) == QStringList{ "+a", "b", "a", "+b" });
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\nDevice: X\r\nInclude: a.txt\r\n#Include: b.txt\r\nDevice: Y\r\n#Include: a.txt\r\nInclude: b.txt\r\n");
	}

	SECTION("Several active profiles in another section are kept")
	{
		folder.write("config.txt", "Preamp: 0 dB\r\nDevice: X\r\nInclude: a.txt\r\nInclude: b.txt\r\nDevice: Y\r\n#Include: c.txt\r\n");
		MainWindow window{ folder.path() };

		profileButtons(window)[2]->click();
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\nDevice: X\r\nInclude: a.txt\r\nInclude: b.txt\r\nDevice: Y\r\nInclude: c.txt\r\n");
	}

	CHECK(messageBoxes.takeMessages().isEmpty());
}

TEST_CASE("Several active profiles in one section", "[window]")
{
	const ConfigFolder folder;
	MessageBoxCloser messageBoxes;

	folder.write("config.txt", "Preamp: 0 dB\r\nInclude: a.txt\r\nInclude: b.txt\r\n#Include: c.txt\r\n");
	MainWindow window{ folder.path() };
	window.show();
	CHECK(shownProfiles(window) == QStringList{ "+a", "+b", "c" });
	SaveCounter saves{ folder };

	const auto click = [&](size_t index, Qt::KeyboardModifiers modifiers) {
		QRadioButton* button = profileButtons(window)[index];
		QTest::mouseClick(button, Qt::LeftButton, modifiers, QPoint{ 5, button->height() / 2 });
		CHECK(saves.takeCount() == 1);
	};

	SECTION("A click on an inactive profile turns off the others")
	{
		click(2, Qt::NoModifier);
		CHECK(shownProfiles(window) == QStringList{ "a", "b", "+c" });
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\n#Include: a.txt\r\n#Include: b.txt\r\nInclude: c.txt\r\n");
	}

	SECTION("A click on an active profile turns off only that one")
	{
		click(0, Qt::NoModifier);
		CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\n#Include: a.txt\r\nInclude: b.txt\r\n#Include: c.txt\r\n");
	}

	SECTION("Ctrl+click changes only the clicked profile")
	{
		click(2, Qt::ControlModifier);
		CHECK(shownProfiles(window) == QStringList{ "+a", "+b", "+c" });
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\nInclude: a.txt\r\nInclude: b.txt\r\nInclude: c.txt\r\n");

		click(1, Qt::ControlModifier);
		CHECK(shownProfiles(window) == QStringList{ "+a", "b", "+c" });
		CHECK(folder.read("config.txt") == "Preamp: 0 dB\r\nInclude: a.txt\r\n#Include: b.txt\r\nInclude: c.txt\r\n");

		click(1, Qt::NoModifier); // The key counts only while it is held
		CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });
	}

	CHECK(messageBoxes.takeMessages().isEmpty());
}

TEST_CASE("Changing the global preamp saves once", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", "Preamp: -5 dB\r\nInclude: a.txt\r\n");
	MessageBoxCloser messageBoxes;
	MainWindow window{ folder.path() };
	SaveCounter saves{ folder };

	preampSpinBox(window).setValue(-6.5);
	CHECK(saves.takeCount() == 1);
	CHECK(folder.read("config.txt") == "Preamp: -6.5 dB\r\nInclude: a.txt\r\n");

	preampCheckBox(window).click();
	CHECK(saves.takeCount() == 1);
	CHECK(folder.read("config.txt") == "#Preamp: -6.5 dB\r\nInclude: a.txt\r\n");
	CHECK_FALSE(preampSpinBox(window).isEnabled());

	preampCheckBox(window).click();
	CHECK(saves.takeCount() == 1);
	CHECK(folder.read("config.txt") == "Preamp: -6.5 dB\r\nInclude: a.txt\r\n");
	CHECK(preampSpinBox(window).isEnabled());

	CHECK(messageBoxes.takeMessages().isEmpty());
}

TEST_CASE("Turning the global preamp off and on keeps its exact value", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", "Preamp: -35.1260 dB\r\n");
	MainWindow window{ folder.path() };
	CHECK(preampSpinBox(window).value() == Approx(-35.13));

	preampCheckBox(window).click();
	CHECK(folder.read("config.txt") == "#Preamp: -35.1260 dB\r\n");
	preampCheckBox(window).click();
	CHECK(folder.read("config.txt") == "Preamp: -35.1260 dB\r\n");

	preampSpinBox(window).stepUp();
	CHECK(folder.read("config.txt") == "Preamp: -34.63 dB\r\n");

	// The next loaded value sets its own limits
	folder.write("config.txt", "Preamp: 1 dB\r\n");
	clickPushButton(window, "Reload from disk");
	preampSpinBox(window).setValue(-35.0);
	CHECK(folder.read("config.txt") == "Preamp: -30 dB\r\n");
}

TEST_CASE("After an external change to config.txt the main window reloads it", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ThreeProfiles);
	MessageBoxCloser messageBoxes;
	auto window = std::make_unique<MainWindow>(folder.path());

	const QByteArray changedConfig = "Preamp: -9 dB\r\nInclude: z.txt\r\n#Include: a.txt\r\nCopy: L=R\r\n";
	folder.write("config.txt", changedConfig);

	SECTION("A click is not applied, and the next one is")
	{
		profileButtons(*window)[0]->click();
		const QStringList messages = messageBoxes.takeMessages();
		REQUIRE(messages.size() == 1);
		CHECK(messages[0].contains("changed outside this program"));
		CHECK(folder.read("config.txt") == changedConfig);
		CHECK(shownProfiles(*window) == QStringList{ "+z", "a" });
		CHECK(preampSpinBox(*window).value() == -9.0);

		profileButtons(*window)[1]->click();
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(folder.read("config.txt") == "Preamp: -9 dB\r\n#Include: z.txt\r\nInclude: a.txt\r\nCopy: L=R\r\n");

		// The next external change is reported too
		folder.write("config.txt", ThreeProfiles);
		profileButtons(*window)[0]->click();
		CHECK(messageBoxes.takeMessages().size() == 1);
		CHECK(folder.read("config.txt") == ThreeProfiles);
		CHECK(shownProfiles(*window) == QStringList{ "a", "+b", "c" });
	}

	SECTION("Several changes in a row give one message")
	{
		preampSpinBox(*window).setValue(-1);
		preampSpinBox(*window).setValue(-2);
		CHECK(messageBoxes.takeMessages().size() == 1);
		CHECK(folder.read("config.txt") == changedConfig);
		CHECK(preampSpinBox(*window).value() == -9.0);
	}

	SECTION("The window is closed before the message appears")
	{
		profileButtons(*window)[0]->click();
		window.reset();
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(folder.read("config.txt") == changedConfig);
	}
}

TEST_CASE("The main window without a readable config.txt", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ThreeProfiles);
	MessageBoxCloser messageBoxes;
	MainWindow window{ folder.path() };
	REQUIRE(QFile::remove(folder.filePath("config.txt")));

	SECTION("A failed save is reported and doesn't create the file")
	{
		profileButtons(window)[0]->click();
		const QStringList messages = messageBoxes.takeMessages();
		REQUIRE(messages.size() == 1);
		CHECK(messages[0].contains("config.txt"));
		CHECK_FALSE(QFile::exists(folder.filePath("config.txt")));
	}

	SECTION("A failed reload turns the controls off until the next successful one")
	{
		clickPushButton(window, "Reload from disk");
		CHECK(messageBoxes.takeMessages().size() == 1);
		CHECK(profileButtons(window).empty());
		CHECK_FALSE(preampCheckBox(window).isEnabled());
		CHECK_FALSE(preampSpinBox(window).isEnabled());

		folder.write("config.txt", ThreeProfiles);
		clickPushButton(window, "Reload from disk");
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });
		CHECK(preampCheckBox(window).isEnabled());
		CHECK(preampSpinBox(window).isEnabled());
	}
}

TEST_CASE("A profile that can't be loaded is not opened in the editor", "[window]")
{
	const ConfigFolder folder;
	folder.write("graphic.txt", "Preamp: -3 dB\r\nGraphicEQ: 25 0; 40 3\r\n");
	const QString fileName = GENERATE("graphic.txt", "missing.txt");

	MessageBoxCloser messageBoxes;
	QWidget parent;
	ProfileEditorWindow::openProfile(folder.filePath(fileName), {}, &parent);
	const QStringList messages = messageBoxes.takeMessages();
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].startsWith("Failed to load profile"));
	CHECK_FALSE(openedEditor(parent));
}

TEST_CASE("Lines without an effect are read-only in the profile editor", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents + "\r\n# GraphicEQ: 25 0; 40 3\r\n\r\nNotes: a <b>title</b>\r\nFilter 2: OFF PK Fc 100 Hz Gain 0 dB Q 0\r\n");

	MessageBoxCloser messageBoxes;
	QWidget parent;
	ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
	REQUIRE(openedEditor(parent));
	CHECK(messageBoxes.takeMessages().isEmpty());
	CHECK(openedEditor(parent)->findChildren<QGroupBox*>().size() == 5); // Blank lines are not shown
	CHECK(openedEditor(parent)->findChild<QScrollArea*>()->findChildren<QCheckBox*>().size() == 2); // The preamp and the peaking filter
}

TEST_CASE("Saving in the profile editor", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents);
	const QByteArray editedProfile = "Preamp: -4.5 dB\r\nFilter: ON PK Fc 1000 Hz Gain 4 dB Q 1.5\r\n";

	MessageBoxCloser messageBoxes;
	QWidget parent;
	ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
	REQUIRE(openedEditor(parent));
	processEvents(); // The response curve can't be updated before the first paint
	openedEditor(parent)->findChild<QDoubleSpinBox*>()->setValue(-4.5); // The preamp: it's on the first line
	CHECK(folder.read("profile.txt") == ProfileContents);

	SECTION("Save writes the changes and closes the editor")
	{
		clickPushButton(*openedEditor(parent), "Save");
		CHECK(messageBoxes.takeMessages() == QStringList{ "Profile saved successfully!" });
		CHECK(folder.read("profile.txt") == editedProfile);
		CHECK_FALSE(openedEditor(parent));
	}

	SECTION("Apply writes the changes and keeps the editor open")
	{
		const auto applyButton = [&]() -> QPushButton& {
			const auto buttons = openedEditor(parent)->findChildren<QPushButton*>();
			const auto button = std::ranges::find(buttons, "Apply", &QPushButton::text);
			REQUIRE(button != buttons.end());
			return **button;
		};

		openedEditor(parent)->activateWindow();
		auto* preampSpin = openedEditor(parent)->findChild<QDoubleSpinBox*>();
		preampSpin->setFocus();
		CHECK(applyButton().isEnabled());
		QTest::mouseClick(&applyButton(), Qt::LeftButton);
		CHECK(openedEditor(parent)->focusWidget() == preampSpin); // To continue editing
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(folder.read("profile.txt") == editedProfile);
		REQUIRE(openedEditor(parent));
		CHECK_FALSE(applyButton().isEnabled());

		// The editor's own changes are not reported as external ones, but later external changes are
		openedEditor(parent)->findChild<QDoubleSpinBox*>()->setValue(-3.0);
		CHECK(applyButton().isEnabled());
		clickPushButton(*openedEditor(parent), "Apply");
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(folder.read("profile.txt") == ProfileContents);

		folder.write("profile.txt", "Preamp: -9 dB\r\n");
		openedEditor(parent)->findChild<QDoubleSpinBox*>()->setValue(-4.5);
		clickPushButton(*openedEditor(parent), "Apply");
		CHECK(messageBoxes.takeMessages().size() == 1);
		CHECK(folder.read("profile.txt") == "Preamp: -9 dB\r\n");
		CHECK(applyButton().isEnabled());

		clickPushButton(*openedEditor(parent), "Cancel");
		folder.write("profile.txt", ProfileContents);
		ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
		CHECK_FALSE(applyButton().isEnabled());
	}

	SECTION("Other lines keep their order after deleting and adding filters")
	{
		clickPushButton(*openedEditor(parent), "Cancel");
		folder.write("profile.txt", "\r\n# a\r\n\r\nFilter 1: ON PEQ Fc 100 Hz Gain 1 dB Q 1\r\n\r\nFilter 2: ON PEQ Fc 200 Hz Gain 1 dB Q 1\r\n");
		ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
		processEvents();

		clickPushButton(*openedEditor(parent), "Delete"); // The first of the two
		clickPushButton(*openedEditor(parent), "Add Filter");
		clickPushButton(*openedEditor(parent), "Save");
		CHECK(messageBoxes.takeMessages() == QStringList{ "Profile saved successfully!" });
		CHECK(folder.read("profile.txt") ==
			"\r\n# a\r\n\r\n\r\nFilter 2: ON PEQ Fc 200 Hz Gain 1 dB Q 1\r\nFilter: ON PK Fc 1000 Hz Gain 0 dB Q 1\r\n");
	}

	SECTION("Cancel discards the changes")
	{
		clickPushButton(*openedEditor(parent), "Cancel");
		CHECK(messageBoxes.takeMessages().isEmpty());
		CHECK(folder.read("profile.txt") == ProfileContents);
		CHECK_FALSE(openedEditor(parent));
	}

	SECTION("External changes are overwritten only after a Yes, which is not the default")
	{
		const QByteArray changedProfile = "Preamp: -9 dB\r\n";
		folder.write("profile.txt", changedProfile);
		clickPushButton(*openedEditor(parent), "Save");
		const QStringList messages = messageBoxes.takeMessages();
		REQUIRE(messages.size() == 1);
		CHECK(messages[0].contains("changed outside this program"));
		CHECK(folder.read("profile.txt") == changedProfile);
		REQUIRE(openedEditor(parent));

		messageBoxes.answer = "&Yes";
		clickPushButton(*openedEditor(parent), "Save");
		CHECK(messageBoxes.takeMessages().size() == 2); // The question and the confirmation
		CHECK(folder.read("profile.txt") == editedProfile);
		CHECK_FALSE(openedEditor(parent));
	}

	SECTION("A deleted profile is created again")
	{
		REQUIRE(QFile::remove(folder.filePath("profile.txt")));
		clickPushButton(*openedEditor(parent), "Save");
		CHECK(messageBoxes.takeMessages() == QStringList{ "Profile saved successfully!" });
		CHECK(folder.read("profile.txt") == editedProfile);
	}

	SECTION("After a failed save, the editor stays open and can save again")
	{
		FileHandle openFile = openWithoutDeleteSharing(folder.filePath("profile.txt"));
		clickPushButton(*openedEditor(parent), "Save");
		openFile.reset();
		const QStringList messages = messageBoxes.takeMessages();
		REQUIRE(messages.size() == 1);
		CHECK(messages[0].startsWith("Failed to save profile"));
		CHECK(folder.read("profile.txt") == ProfileContents);
		REQUIRE(openedEditor(parent));

		clickPushButton(*openedEditor(parent), "Save");
		CHECK(messageBoxes.takeMessages() == QStringList{ "Profile saved successfully!" });
		CHECK(folder.read("profile.txt") == editedProfile);
	}
}

TEST_CASE("The sliders of the spectrum remember their values", "[window]")
{
	// Values of the fall speed and the smoothing slider
	const auto sliderValues = [](const SpectrumControls& controls) {
		std::vector<int> values;
		for (const QSlider* slider : controls.findChildren<QSlider*>())
			values.push_back(slider->value());
		return values;
	};

	QSettings{}.clear();
	{
		const SpectrumControls controls;
		CHECK(sliderValues(controls) == std::vector{ 40, 1 });

		controls.findChildren<QSlider*>()[0]->setValue(120);
		controls.findChildren<QSlider*>()[1]->setValue(3);
	}
	CHECK(sliderValues(SpectrumControls{}) == std::vector{ 120, 3 });

	// Values that the sliders can't have saved
	QSettings{}.setValue("spectrum/fallSpeed", 5000);
	QSettings{}.setValue("spectrum/smoothing", 7);
	CHECK(sliderValues(SpectrumControls{}) == std::vector{ 200, 1 });
}

TEST_CASE("The profile editor remembers whether it shows the spectrum", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents);
	QSettings{}.clear();
	QWidget parent;

	const auto openEditor = [&] {
		ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
		REQUIRE(openedEditor(parent));
	};
	const auto checkBox = [&](const QString& text) -> QCheckBox& {
		for (QCheckBox* box : openedEditor(parent)->findChildren<QCheckBox*>())
		{
			if (box->text() == text)
				return *box;
		}
		FAIL("No check box " << text.toStdString());
		std::unreachable();
	};
	const auto slider = [&]() -> QSlider& { return *openedEditor(parent)->findChild<QSlider*>(); };

	openEditor();
	CHECK(checkBox("Spectrum").isChecked());
	CHECK(slider().isEnabled());
	QTest::qWait(100); // Several updates, without an output device too

	checkBox("Spectrum").click();
	CHECK_FALSE(slider().isEnabled());
	QTest::qWait(50);
	clickPushButton(*openedEditor(parent), "Cancel");

	openEditor();
	CHECK_FALSE(checkBox("Spectrum").isChecked());
	CHECK_FALSE(slider().isEnabled());

	checkBox("Spectrum").click();
	CHECK(slider().isEnabled());
	QTest::qWait(50);
}

TEST_CASE("The profile editor remembers its size and where the filter list is", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents);
	QSettings{}.clear();
	QWidget parent;

	const auto openEditor = [&]() -> QMainWindow& {
		ProfileEditorWindow::openProfile(folder.filePath("profile.txt"), {}, &parent);
		REQUIRE(openedEditor(parent));
		return *openedEditor(parent);
	};
	const auto filtersDock = [&] { return openedEditor(parent)->findChild<QDockWidget*>(); };

	QMainWindow& editor = openEditor();
	CHECK(editor.dockWidgetArea(filtersDock()) == Qt::BottomDockWidgetArea);
	CHECK(editor.height() == 600);

	// The plot gets the extra space
	processEvents();
	const int plotHeight = editor.centralWidget()->height();
	const int filtersHeight = filtersDock()->height();
	editor.resize(editor.width(), 750);
	processEvents();
	CHECK(filtersDock()->height() == filtersHeight);
	CHECK(editor.centralWidget()->height() == plotHeight + 150);
	CAPTURE(plotHeight, filtersHeight);
	CHECK(plotHeight >= 200);
	CHECK(filtersHeight >= 200);

	// Side by side, the editor needs more width: the window grows if it is too narrow
	editor.addDockWidget(Qt::RightDockWidgetArea, filtersDock());
	editor.resize(300, 500);
	processEvents();
	CHECK(editor.width() >= editor.minimumSizeHint().width());
	CHECK(filtersDock()->width() >= 300);
	clickPushButton(editor, "Cancel");

	QMainWindow& reopenedEditor = openEditor();
	CHECK(reopenedEditor.dockWidgetArea(filtersDock()) == Qt::RightDockWidgetArea);
	CHECK_FALSE(filtersDock()->isFloating());
	CHECK(reopenedEditor.size().height() == 500);

	filtersDock()->setFloating(true);
	clickPushButton(reopenedEditor, "Cancel");
	openEditor();
	CHECK(filtersDock()->isFloating());
}

TEST_CASE("Saving config.txt in the text editor reloads the main window", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ThreeProfiles);
	MessageBoxCloser messageBoxes;
	const TextEditorCloser editorCloser;
	const MainWindow window{ folder.path() };
	CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });

	clickPushButton(window, "Edit config.txt");
	clickPushButton(window, "Edit config.txt");
	REQUIRE(textEditors().size() == 1); // The second click found the open one
	TextEditorWindow& editor = *textEditors()[0];
	CHECK(editor.windowTitle() == "config.txt[*] [" + QDir::toNativeSeparators(folder.path()) + "]");

	const auto labels = editor.findChildren<QLabel*>();
	CHECK(std::ranges::any_of(labels, [](const QLabel* label) { return label->text().contains("Equalizer APO"); })); // The language, in the status line

	editor.findChild<QPlainTextEdit*>()->appendPlainText("Include: d.txt");
	CHECK(editor.isWindowModified());
	CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c" });
	saveInTextEditor(editor);
	CHECK_FALSE(editor.isWindowModified());
	CHECK(folder.read("config.txt") == ThreeProfiles + "\r\nInclude: d.txt");
	CHECK(shownProfiles(window) == QStringList{ "a", "+b", "c", "+d" });

	// The loaded state matches the file, so the next change is not discarded
	profileButtons(window)[0]->click();
	CHECK(messageBoxes.takeMessages().isEmpty());
	CHECK(shownProfiles(window) == QStringList{ "+a", "b", "c", "d" });
	CHECK(folder.read("config.txt").contains("\r\nInclude: a.txt\r\n#Include: b.txt\r\n"));
}

TEST_CASE("The text editor keeps the ANSI encoding of a file", "[window]")
{
	const QByteArray ansiText = "# \xE4\xF6\r\nPreamp: -3 dB\r\n";
	if (QString::fromLocal8Bit(ansiText).toLocal8Bit() != ansiText)
	{
		WARN("Not tested: this system has UTF-8 or a multi-byte encoding as its ANSI encoding");
		return;
	}

	const ConfigFolder folder;
	folder.write("config.txt", ansiText);
	MessageBoxCloser messageBoxes;
	const TextEditorCloser editorCloser;
	const MainWindow window{ folder.path() };
	clickPushButton(window, "Edit config.txt");
	TextEditorWindow& editor = *textEditors().at(0);
	CHECK(editor.findChild<QPlainTextEdit*>()->toPlainText() == QString::fromLocal8Bit("# \xE4\xF6\nPreamp: -3 dB\n"));

	editor.findChild<QPlainTextEdit*>()->insertPlainText("# ");
	saveInTextEditor(editor);
	CHECK(folder.read("config.txt") == "# " + ansiText);
	CHECK(messageBoxes.takeMessages().isEmpty());

	// A character that the encoding lacks is reported, not replaced
	editor.findChild<QPlainTextEdit*>()->insertPlainText("日");
	saveInTextEditor(editor);
	CHECK(messageBoxes.takeMessages().size() == 1);
	CHECK(editor.isWindowModified());
	CHECK(folder.read("config.txt") == "# " + ansiText);
	CHECK_FALSE(encodeTextFile("日", { .encoding = "Locale" })); // Another name for the ANSI encoding, with a converter of its own
}

TEST_CASE("The text editor saves a file that another program blocks for a moment", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents);
	MessageBoxCloser messageBoxes;
	const TextEditorCloser editorCloser;
	REQUIRE(openTextEditor(folder.filePath("profile.txt")));
	TextEditorWindow& editor = *textEditors().at(0);
	int savedCount = 0;
	QObject::connect(&editor.editor(), &TextFileEditor::saved, [&] { ++savedCount; });

	editor.findChild<QPlainTextEdit*>()->insertPlainText("# Edited\n");
	{
		FileHandle openFile = openWithoutDeleteSharing(folder.filePath("profile.txt"));
		const std::jthread otherProgram{ [&openFile] {
			std::this_thread::sleep_for(std::chrono::milliseconds{ 120 });
			openFile.reset();
		} };
		saveInTextEditor(editor);
	}
	CHECK(messageBoxes.takeMessages().isEmpty());
	CHECK(savedCount == 1);
	CHECK(folder.read("profile.txt") == "# Edited\r\n" + ProfileContents);
}

TEST_CASE("Closing the text editor with unsaved changes", "[window]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", ProfileContents);
	MessageBoxCloser messageBoxes;
	const TextEditorCloser editorCloser;
	REQUIRE(openTextEditor(folder.filePath("profile.txt")));
	textEditors().at(0)->findChild<QPlainTextEdit*>()->insertPlainText("# Edited\n");

	const auto closeAndAnswer = [&messageBoxes](const QString& buttonText) {
		messageBoxes.answer = buttonText;
		textEditors().at(0)->close();
		CHECK(messageBoxes.takeMessages().size() == 1);
	};

	closeAndAnswer("Cancel");
	REQUIRE(textEditors().size() == 1);
	CHECK(folder.read("profile.txt") == ProfileContents);

	SECTION("Discard")
	{
		closeAndAnswer("&Discard");
		CHECK(textEditors().empty());
		CHECK(folder.read("profile.txt") == ProfileContents);
	}

	SECTION("A closed window that is not deleted yet doesn't ask again, and is not reused")
	{
		TextEditorWindow* closedWindow = textEditors().at(0);
		messageBoxes.answer = "&Discard";
		closedWindow->close();
		QCloseEvent secondClose;
		QApplication::sendEvent(closedWindow, &secondClose);
		CHECK(secondClose.isAccepted());
		CHECK(openTextEditor(folder.filePath("profile.txt")) != closedWindow);
		CHECK(messageBoxes.takeMessages().size() == 1);
		CHECK(textEditors().size() == 1);
	}

	SECTION("Save")
	{
		closeAndAnswer("&Save");
		CHECK(textEditors().empty());
		CHECK(folder.read("profile.txt") == "# Edited\r\n" + ProfileContents);
	}
}

TEST_CASE("Exit closes the text editors and then the main window", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ThreeProfiles);
	folder.write("a.txt", ProfileContents);
	folder.write("b.txt", ProfileContents);
	MessageBoxCloser messageBoxes;
	const TextEditorCloser editorCloser;
	MainWindow window{ folder.path() };
	window.show();
	REQUIRE(openTextEditor(folder.filePath("a.txt")));
	TextEditorWindow* modifiedEditor = openTextEditor(folder.filePath("b.txt"));
	REQUIRE(modifiedEditor);
	modifiedEditor->findChild<QPlainTextEdit*>()->insertPlainText("# Edited\n");

	messageBoxes.answer = "Cancel";
	triggerAction(window, "E&xit");
	CHECK(messageBoxes.takeMessages().size() == 1);
	CHECK(window.isVisible());
	CHECK(textEditors().size() == 2); // The editor without changes stays open too

	messageBoxes.answer = "&Discard";
	triggerAction(window, "E&xit");
	CHECK(messageBoxes.takeMessages().size() == 1);
	CHECK_FALSE(window.isVisible());
	CHECK(textEditors().empty());
	CHECK(folder.read("b.txt") == ProfileContents);
}

TEST_CASE("The About dialog opens from the menu", "[window]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ThreeProfiles);
	MessageBoxCloser messageBoxes;
	const MainWindow window{ folder.path() };
	triggerAction(window, "&About");
	const QStringList dialogs = messageBoxes.takeMessages();
	REQUIRE(dialogs.size() == 1);
	CHECK(dialogs[0].startsWith("About "));
}

TEST_CASE("The host prepares every new text editor window once", "[window]")
{
	const ConfigFolder folder;
	folder.write("a.txt", "");
	folder.write("b.txt", "");
	const TextEditorCloser editorCloser;

	QStringList pathsAtInitialization;
	const TextEditorWindow::Options options{ .settingsRootKey = "textEditor",
		.initialize = [&](const TextEditorWindow& newWindow) { pathsAtInitialization << newWindow.editor().filePath(); } };
	const TextEditorWindow* window = TextEditorWindow::openFile(folder.filePath("a.txt"), nullptr, options);
	REQUIRE(window);
	CHECK(TextEditorWindow::openFile(folder.filePath("A.TXT"), nullptr, options) == window);
	CHECK(TextEditorWindow::openFile(folder.filePath("b.txt"), nullptr, options) != window);
	CHECK(pathsAtInitialization == QStringList{ "", "" }); // Twice, and before the file is opened

	// A file that doesn't exist yet, in two spellings
	const TextEditorWindow* newFileWindow = TextEditorWindow::openFile(folder.filePath("new.txt"), nullptr, options);
	REQUIRE(newFileWindow);
	CHECK(TextEditorWindow::openFile(folder.filePath("./NEW.txt"), nullptr, options) == newFileWindow);
}
