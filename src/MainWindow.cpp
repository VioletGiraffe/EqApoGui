#include "MainWindow.h"
#include "ConfigFile.h"
#include "ProfileEditorWindow.h"
#include "version.h"

#include "appdialogs/caboutdialog.h"
#include "texteditorwindow.h"
#include "textfileeditor.h"
#include "widgets/widgetutils.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

MainWindow::MainWindow(const QString& configFolder, QWidget* parent) : QMainWindow(parent), _config(configFolder)
{
	setWindowTitle(QString{"Equalizer APO Profile Selector v"} + VersionString);

	menuBar()->addMenu("&File")->addAction("E&xit", this, &MainWindow::exitApplication);
	menuBar()->addMenu("&Help")->addAction("&About", this, &MainWindow::showAboutDialog);

	QWidget* centralWidget = new QWidget(this);

	QVBoxLayout* mainLayout = new QVBoxLayout(centralWidget);
	// Preamp section
	preampCheck = new QCheckBox("Preamp", this);
	preampSpin = new QDoubleSpinBox(this);
	preampSpin->setSingleStep(0.5);
	preampSpin->setSuffix(" dB");
	preampSpin->setEnabled(false);
	QHBoxLayout* preampLayout = new QHBoxLayout;
	preampLayout->addWidget(preampCheck);
	preampLayout->addWidget(preampSpin);
	mainLayout->addLayout(preampLayout);
	// Profiles section
	QGroupBox* profilesGroupBox = new QGroupBox("EQ Profiles", this);
	QVBoxLayout* groupBoxLayout = new QVBoxLayout(profilesGroupBox);

	// Search widget (initially hidden)
	searchWidget = new QWidget(profilesGroupBox);
	QHBoxLayout* searchLayout = new QHBoxLayout(searchWidget);
	searchLayout->setContentsMargins(0, 0, 0, 0);
	
	searchEdit = new QLineEdit(searchWidget);
	searchEdit->setPlaceholderText("Search profiles... (Ctrl+F to focus, Esc to clear)");
	searchEdit->setClearButtonEnabled(true);
	searchLayout->addWidget(searchEdit);
	
	searchResultLabel = new QLabel(searchWidget);
	searchResultLabel->setStyleSheet("color: gray;");
	searchLayout->addWidget(searchResultLabel);
	
	searchWidget->setVisible(false);
	groupBoxLayout->addWidget(searchWidget);

	scrollArea = new QScrollArea(profilesGroupBox);
	scrollArea->setWidgetResizable(true);  // Automatically resizes viewport widget to fit contents
	scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	groupBoxLayout->addWidget(scrollArea);

	QWidget* scrollContent = new QWidget(scrollArea);
	scrollLayout = new QGridLayout(scrollContent);
	scrollLayout->setColumnStretch(0, 1);
	scrollLayout->setColumnStretch(1, 1);
	scrollLayout->setAlignment(Qt::AlignTop);
	scrollLayout->setContentsMargins(0, 0, 0, 0);
	scrollArea->setWidget(scrollContent);

	profileButtonGroup = new QButtonGroup(this);
	profileButtonGroup->setExclusive(false); // Allow none selected
	mainLayout->addWidget(profilesGroupBox);

	auto* buttonsLayout = new QHBoxLayout;
	buttonsLayout->setSpacing(1);
	QPushButton* newConfigButton = new QPushButton("Create new EQ", this);
	buttonsLayout->addWidget(newConfigButton);
	connect(newConfigButton, &QPushButton::clicked, this, &MainWindow::createNewConfig);

	QPushButton* editConfigTxt = new QPushButton("Edit config.txt", this);
	connect(editConfigTxt, &QPushButton::clicked, this, &MainWindow::editConfigTxt);
	buttonsLayout->addWidget(editConfigTxt);

	QPushButton* reloadFromDisk = new QPushButton("Reload from disk", this);
	connect(reloadFromDisk, &QPushButton::clicked, this, &MainWindow::loadConfig);
	buttonsLayout->addWidget(reloadFromDisk);

	QPushButton* openFolder = new QPushButton("Open config folder", this);
	connect(openFolder, &QPushButton::clicked, this, [this] {
		QDesktopServices::openUrl(QUrl::fromLocalFile(_config.configFolder()));
	});
	buttonsLayout->addWidget(openFolder);

	mainLayout->addLayout(buttonsLayout);
	//mainLayout->addStretch();
	setCentralWidget(centralWidget);

	loadConfig();

	connect(profileButtonGroup, &QButtonGroup::buttonToggled, this, &MainWindow::applyProfileSelection);
	connect(preampCheck, &QCheckBox::toggled, this, [this](bool checked) {
		applyPreamp(_config.preamp().gain, checked); // Not the value of the spin box: it is rounded
	});
	connect(preampCheck, &QCheckBox::toggled, preampSpin, &QDoubleSpinBox::setEnabled);
	connect(preampSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double gain) {
		applyPreamp(gain, preampCheck->isChecked());
	});

	// Search functionality
	connect(searchEdit, &QLineEdit::textChanged, this, &MainWindow::filterProfiles);
	
	// Ctrl+F to focus search
	QShortcut* searchShortcut = new QShortcut(QKeySequence::Find, this);
	connect(searchShortcut, &QShortcut::activated, this, &MainWindow::focusSearch);
	
	// Escape to clear search and hide search widget
	QShortcut* escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), searchEdit);
	connect(escapeShortcut, &QShortcut::activated, this, [this] {
		searchEdit->clear();
		searchWidget->setVisible(false);
	});

	// Set the window height to half of the screen height or 600, whichever is smaller
	const int screenHeight = screen() ? screen()->size().height() : 720;
	const int windowHeight = std::max(screenHeight * 2 / 3, 400);
	adjustSize();
	resize(width(), windowHeight);
}

void MainWindow::exitApplication()
{
	// This window closes last: it stays open if the user cancels at a text editor's question about unsaved changes.
	// No profile editor can be open here: it is modal, so this menu is blocked.
	auto textEditors = WidgetUtils::findTopLevelWindows<TextEditorWindow>();
	std::ranges::partition(textEditors, &QWidget::isWindowModified); // Those that ask come first, so that cancelling keeps the rest open too
	for (auto* textEditor : textEditors)
	{
		if (!textEditor->close())
			return;
	}
	close();
}

void MainWindow::showAboutDialog()
{
	const CAboutDialog::Acknowledgement acknowledgements[] = {
		{ "Syntax highlighter", "syntax-highlighting by KDE", "https://invent.kde.org/frameworks/syntax-highlighting", "MIT, syntax definitions under their own licenses" },
		{ "Fast Fourier transform", "KISS FFT by mborgerding", "https://github.com/mborgerding/kissfft", "BSD-3-Clause" },
		{ "Unit testing framework", "Catch2 v2 by catchorg", "https://github.com/catchorg/Catch2/tree/v2.x", "BSL 1.0" },
	};

	CAboutDialog dialog(VersionString, this, "2025");
	dialog.addAcknowledgements(acknowledgements);
	dialog.exec();
}

void MainWindow::createNewConfig()
{
	QString fileName = QInputDialog::getText(this, "New Config File",
											 "Enter config file name (you can include or omit the .txt extension):", QLineEdit::Normal, "").trimmed();

	if (fileName.isEmpty())
		return;

	// createNewProfile() looks for the profile in the loaded list, so the list must match the file
	if (!loadConfig())
		return;

	const auto result = _config.createNewProfile(fileName);
	if (!result.has_value())
	{
		QMessageBox::critical(this, "Error", result.error());
		return;
	}

	// Refresh UI to reflect the newly added profile
	loadConfig();
	editFile(result.value());
}

void MainWindow::applyPreamp(double gain, bool enabled)
{
	_config.setPreampGain(gain, enabled);
	saveConfig();
}

void MainWindow::applyProfileSelection(const QAbstractButton* changedButton, bool checked)
{
	assert(profileButtons.size() == _config.profiles().size());

	const auto changed = std::find(profileButtons.begin(), profileButtons.end(), changedButton);
	assert(changed != profileButtons.end());

	const bool turnOffOthers = checked && !QGuiApplication::keyboardModifiers().testFlag(Qt::ControlModifier);
	const qsizetype section = _config.profiles()[changed - profileButtons.begin()].section;

	// The whole selection is saved once, below
	const QSignalBlocker groupBlocker(profileButtonGroup);
	for (size_t i = 0; i < profileButtons.size(); ++i)
	{
		if (turnOffOthers && profileButtons[i] != changedButton && _config.profiles()[i].section == section)
			profileButtons[i]->setChecked(false);
		_config.setProfileEnabled(i, profileButtons[i]->isChecked());
	}
	saveConfig();
}

void MainWindow::saveConfig()
{
	const auto result = _config.saveState();
	if (result == EqApoConfig::SaveResult::Saved || _saveProblemPending)
		return;

	// This runs inside a signal of the control that the user is operating. Once the signal returns, the control continues with
	// the state it had before: after a message box or a reload here, a spin box could keep stepping with no key held.
	// Both are queued for that reason, once per problem, because one key press can try to save several times.
	_saveProblemPending = true;
	QMetaObject::invokeMethod(this, [this, result] {
		_saveProblemPending = false;
		if (!result)
			QMessageBox::critical(this, "Error", result.error());
		else if (loadConfig())
		{
			QMessageBox::information(this, "Configuration reloaded",
				"config.txt was changed outside this program, so it has been reloaded.\nYour last change was not applied. Please make it again.");
		}
	}, Qt::QueuedConnection);
}

bool MainWindow::loadConfig()
{
	// Filling in the controls must not save the config
	const QSignalBlocker groupBlocker(profileButtonGroup);
	const QSignalBlocker preampCheckBlocker(preampCheck);
	const QSignalBlocker preampSpinBlocker(preampSpin);

	const auto removeFromList = [this](QWidget* widget) {
		scrollLayout->removeWidget(widget);
		widget->hide(); // A message box shown before control returns to the event loop delays the deletion
		widget->deleteLater();
	};

	for (auto* btn : profileButtons)
	{
		profileButtonGroup->removeButton(btn);
		removeFromList(btn);
	}
	for (auto* label : sectionLabels)
	{
		if (label)
			removeFromList(label);
	}

	profileButtons.clear();
	const auto result = _config.reloadConfig();
	sectionLabels.assign(_config.sections().size(), nullptr);
	if (!result)
		QMessageBox::critical(this, "Error", result.error());

	QWidget* lastCheckedButton = nullptr;

	// The next free cell. Explicit, because the layout doesn't reuse the cells of removed widgets.
	int row = 0;
	int column = 0;

	for (const auto& profile: _config.profiles())
	{
		const auto& [sectionTitle, devicePattern] = _config.sections()[profile.section];
		if (auto*& label = sectionLabels[profile.section]; !label && !sectionTitle.isEmpty())
		{
			label = new QLabel(this);
			label->setTextFormat(Qt::PlainText);
			label->setText(sectionTitle);
			label->setWordWrap(true);
			label->setStyleSheet("color: gray;");

			if (column > 0)
			{
				column = 0;
				++row;
			}
			scrollLayout->addWidget(label, row++, 0, 1, -1); // -1: up to the last column
		}

		QString name = profile.name;
		if (name.endsWith(".txt", Qt::CaseInsensitive))
			name.chop(4);
		QRadioButton* profileRadio = new QRadioButton(name, this);
		profileRadio->setToolTip("Ctrl+click to combine several profiles");
		connect(profileRadio, &QRadioButton::toggled, [profileRadio](bool checked) {
			QFont f = profileRadio->font();
			f.setBold(checked);
			profileRadio->setFont(f);
		});

		profileButtonGroup->addButton(profileRadio);
		profileButtons.push_back(profileRadio);
		if (profile.enabled)
		{
			profileRadio->setChecked(true);
			lastCheckedButton = profileRadio;
		}
		scrollLayout->addWidget(profileRadio, row, column);
		if (++column == scrollLayout->columnCount())
		{
			column = 0;
			++row;
		}

		profileRadio->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(profileRadio, &QWidget::customContextMenuRequested, this, [this, profileRadio, name{ profile.name }, devicePattern{ devicePattern }](QPoint pos) {
			QMenu contextMenu(this);
			
			QAction* editProfileAction = contextMenu.addAction("Edit Profile...");
			connect(editProfileAction, &QAction::triggered, [this, name, devicePattern]() {
				// An Include path can be absolute
				ProfileEditorWindow::openProfile(QDir{ _config.configFolder() }.filePath(name), devicePattern, this);
			});
			
			QAction* openAction = contextMenu.addAction("Edit as Text...");
			connect(openAction, &QAction::triggered, [this, name]() {
				editFile(name);
			});
			
			contextMenu.exec(profileRadio->mapToGlobal(pos));
		});
	}

	const auto preamp = _config.preamp();
	preampSpin->setRange(std::min(preamp.gain, -30.0), std::max(preamp.gain, 30.0)); // The file can have any value
	preampSpin->setValue(preamp.gain);
	preampSpin->setEnabled(preamp.enabled);
	preampCheck->setChecked(preamp.enabled);
	preampCheck->setEnabled(result.has_value());

	if (lastCheckedButton)
	{
		// The button is the context: the next loadConfig() call can delete it before the timer fires
		QTimer::singleShot(0, lastCheckedButton, [this, lastCheckedButton] {
			scrollArea->ensureWidgetVisible(lastCheckedButton);
		});
	}

	filterProfiles(searchEdit->text());
	return result.has_value();
}

void MainWindow::editConfigTxt()
{
	// Without the reload, the next change made here would be discarded, because the file doesn't match the loaded state
	if (const auto* window = editFile("config.txt"))
		connect(&window->editor(), &TextFileEditor::saved, this, &MainWindow::loadConfig, Qt::UniqueConnection); // The editor may have been open already
}

TextEditorWindow* MainWindow::editFile(const QString& fileName)
{
	const QString filePath = QDir{ _config.configFolder() }.filePath(fileName); // An Include path can be absolute
	return TextEditorWindow::openFile(filePath, this, {
		.settingsRootKey = "textEditor",
		.encoding = encodingForTextEditor(filePath),
		.initialize = [](TextEditorWindow& window) { window.editor().setLanguage("Equalizer APO"); } // See syntax/equalizer-apo.xml
	});
}

void MainWindow::filterProfiles(const QString& searchText)
{
	const QString lowerSearch = searchText.toLower().remove(' ');
	size_t visibleCount = 0;
	std::vector<bool> sectionHasMatches(sectionLabels.size(), false);

	for (size_t i = 0; i < profileButtons.size(); ++i)
	{
		auto* btn = profileButtons[i];
		const bool matches = btn->text().toLower().remove(' ').contains(lowerSearch); // An empty search matches every profile
		btn->setVisible(matches);
		if (matches)
		{
			++visibleCount;
			sectionHasMatches[_config.profiles()[i].section] = true;
		}
	}

	for (size_t i = 0; i < sectionLabels.size(); ++i)
	{
		if (sectionLabels[i])
			sectionLabels[i]->setVisible(sectionHasMatches[i]);
	}

	// Update result label
	if (searchText.isEmpty())
		searchResultLabel->clear();
	else if (visibleCount == 0)
		searchResultLabel->setText("No matches");
	else if (visibleCount == profileButtons.size())
		searchResultLabel->setText(QString("All %1 profiles").arg(visibleCount));
	else
		searchResultLabel->setText(QString("%1 of %2").arg(visibleCount).arg(profileButtons.size()));
}

void MainWindow::focusSearch()
{
	searchWidget->setVisible(true);
	searchEdit->setFocus();
	searchEdit->selectAll();
}
