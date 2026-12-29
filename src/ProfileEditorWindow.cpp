#include "ProfileEditorWindow.h"
#include "ConfigFile.h"
#include "OutputDevice.h"
#include "ProfileParser.h"
#include "spectrum/SpectrumControls.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdint>
#include <utility>

inline constexpr auto WindowGeometryKey = "profileEditor/geometry";
inline constexpr auto WindowLayoutKey = "profileEditor/docks";
inline constexpr auto SpectrumVisibleKey = "spectrum/visibleInEditor";

void ProfileEditorWindow::openProfile(const QString& profilePath, const QString& devicePattern, QWidget* parent)
{
	auto profile = ProfileParser::parseProfile(profilePath);
	if (!profile)
	{
		QMessageBox::critical(parent, "Error", "Failed to load profile:\n" + profile.error());
		return;
	}

	auto* editorWindow = new ProfileEditorWindow(profilePath, devicePattern, std::move(*profile), parent);
	editorWindow->setAttribute(Qt::WA_DeleteOnClose);
	editorWindow->setWindowModality(Qt::ApplicationModal);
	editorWindow->show();
}

ProfileEditorWindow::ProfileEditorWindow(const QString& profilePath, const QString& devicePattern, ProfileData profile, QWidget* parent)
	: QMainWindow(parent), _profilePath(profilePath), _fileHash(std::move(profile.fileHash)), _filters(std::move(profile.filters))
{
	setWindowTitle("Edit Profile: " + QFileInfo(profilePath).fileName());
	resize(800, 600); // No fixed minimum size: that would let the window be smaller than what the current layout needs

	// The border between the plot and the filter list can be dragged, but is invisible by default.
	// The accent color stands out in both the light and the dark theme. The gray colors of the palette don't.
	// The status bar draws lines between its buttons by default.
	setStyleSheet("QMainWindow::separator { background: palette(accent); width: 3px; height: 3px; }"
		"QMainWindow::separator:hover { background: palette(window-text); }"
		"QStatusBar::item { border: none; }");

	_responseWidget = new FrequencyResponseWidget(this);
	// E-APO computes filter coefficients at the render device's rate, so the drawn curve must too
	const auto updateSampleRate = [this, devicePattern] {
		if (const uint32_t deviceSampleRate = outputDeviceSampleRate(devicePattern); deviceSampleRate != 0)
			_responseWidget->setSampleRate(deviceSampleRate);
	};
	updateSampleRate();

	// The device or its rate can change while the editor is open
	QTimer* sampleRateTimer = new QTimer(this);
	connect(sampleRateTimer, &QTimer::timeout, this, updateSampleRate);
	sampleRateTimer->start(1000);

	_responseWidget->setMinimumHeight(200);
	_responseWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	auto* plotContainer = new QWidget(this);
	auto* plotLayout = new QVBoxLayout(plotContainer);
	plotLayout->setContentsMargins(0, 0, 0, 0);
	plotLayout->setSpacing(0);
	plotLayout->addWidget(_responseWidget, 1);
	plotLayout->addWidget(createSpectrumControls());
	setCentralWidget(plotContainer); // Gets the extra space when the window grows: docks keep their size

	// Filter list
	QWidget* filtersContainer = new QWidget(this);
	QVBoxLayout* filtersLayout = new QVBoxLayout(filtersContainer);
	filtersLayout->setSpacing(0);

	_filterScrollArea = new QScrollArea(this);
	_filterScrollArea->setWidgetResizable(true);
	_filterScrollArea->setMinimumHeight(150);
	_filterScrollArea->setMinimumWidth(300); // At a side of the plot, the list gets only its minimum width at first

	QWidget* scrollContent = new QWidget();
	_filterListLayout = new QVBoxLayout(scrollContent);
	_filterListLayout->setAlignment(Qt::AlignTop);
	_filterListLayout->setContentsMargins(0, 0, 0, 0);
	_filterListLayout->setSpacing(2);

	_filterScrollArea->setWidget(scrollContent);

	filtersLayout->addWidget(_filterScrollArea);

	// Add filter button
	QPushButton* addFilterButton = new QPushButton("Add Filter", this);
	connect(addFilterButton, &QPushButton::clicked, this, &ProfileEditorWindow::addFilter);
	filtersLayout->addWidget(addFilterButton);

	// Can be moved to any side of the plot, or out of the window
	auto* filtersDock = new QDockWidget("Filters", this);
	filtersDock->setObjectName("filtersDock"); // Identifies it in the saved layout
	filtersDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable); // Not closable: there is no way to open it again
	filtersDock->setWidget(filtersContainer);
	addDockWidget(Qt::BottomDockWidgetArea, filtersDock);
	resizeDocks({ filtersDock }, { height() / 2 }, Qt::Vertical);

	// In the status bar: it stays at the bottom of the window wherever the filter list is
	QPushButton* saveButton = new QPushButton("Save", this);
	connect(saveButton, &QPushButton::clicked, this, &ProfileEditorWindow::saveAndClose);
	statusBar()->addPermanentWidget(saveButton);

	QPushButton* cancelButton = new QPushButton("Cancel", this);
	connect(cancelButton, &QPushButton::clicked, this, &ProfileEditorWindow::close);
	statusBar()->addPermanentWidget(cancelButton);

	_applyButton = new QPushButton("Apply", this);
	_applyButton->setToolTip("Saves the changes and keeps the editor open");
	_applyButton->setEnabled(false);
	// A click leaves the focus in the edited field. Otherwise it would move on to a filter's check box when the button is disabled.
	_applyButton->setFocusPolicy(Qt::TabFocus);
	connect(_applyButton, &QPushButton::clicked, this, &ProfileEditorWindow::applyChanges);
	statusBar()->addPermanentWidget(_applyButton);

	// Without saved values, both calls change nothing
	const QSettings settings;
	restoreGeometry(settings.value(WindowGeometryKey).toByteArray());
	restoreState(settings.value(WindowLayoutKey).toByteArray());

	// Close on Escape key
	QShortcut* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this, nullptr, nullptr, Qt::WindowShortcut);
	connect(escShortcut, &QShortcut::activated, this, &ProfileEditorWindow::close);

	rebuildFilterUI();
	_responseWidget->setFilters(_filters);
}

void ProfileEditorWindow::closeEvent(QCloseEvent* event)
{
	QSettings settings;
	settings.setValue(WindowGeometryKey, saveGeometry());
	settings.setValue(WindowLayoutKey, saveState());

	QMainWindow::closeEvent(event);
}

void ProfileEditorWindow::rebuildFilterUI()
{
	// Clear existing widgets
	QLayoutItem* item;
	while ((item = _filterListLayout->takeAt(0)) != nullptr)
	{
		if (item->widget())
			item->widget()->deleteLater();
		delete item;
	}

	// Create widgets for each filter
	for (size_t i = 0; i < _filters.size(); ++i)
	{
		if (_filters[i]->displayName().isEmpty()) // Blank line
			continue;

		createFilterWidget(_filterListLayout, _filters[i].get(), static_cast<int>(i));
	}
}

void ProfileEditorWindow::createFilterWidget(QVBoxLayout* layout, IFilter* filter, int index)
{
	QGroupBox* filterBox = new QGroupBox(this);
	QHBoxLayout* boxLayout = new QHBoxLayout(filterBox);
	boxLayout->setContentsMargins(0, 1, 0, 1);
	boxLayout->setSpacing(6);

	auto* preamp = dynamic_cast<PreampFilter*>(filter);
	auto* biquad = dynamic_cast<BiquadFilter*>(filter);

	// Lines without an effect are read-only text, no enable checkbox
	if (!preamp && !biquad)
	{
		QLabel* label = new QLabel(filterBox);
		label->setTextFormat(Qt::PlainText);
		label->setText(filter->displayName());
		label->setStyleSheet("color: gray;");
		boxLayout->addWidget(label);
		boxLayout->addStretch();
		layout->addWidget(filterBox);
		return;
	}

	// Enable checkbox
	QCheckBox* enableCheck = new QCheckBox(filterBox);
	enableCheck->setChecked(filter->isEnabled());
	connect(enableCheck, &QCheckBox::toggled, this, [this, filter](bool checked) {
		filter->setEnabled(checked);
		onFilterChanged();
	});
	boxLayout->addWidget(enableCheck);

	if (preamp)
	{
		// Preamp controls
		boxLayout->addWidget(new QLabel("Preamp Gain:", filterBox));

		QDoubleSpinBox* gainSpin = new QDoubleSpinBox(filterBox);
		gainSpin->setRange(-60.0, 60.0);
		gainSpin->setSingleStep(0.5);
		gainSpin->setSuffix(" dB");
		gainSpin->setValue(preamp->gain());
		connect(gainSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, preamp](double value) {
			preamp->setGain(value);
			onFilterChanged();
		});
		boxLayout->addWidget(gainSpin);
	}
	else
	{
		struct TypeEntry { const char* label; BiquadType type; bool centerFreq; };
		static constexpr TypeEntry typeEntries[] = {
			{ "PK (peaking)", BiquadType::Peaking, false },
			{ "LP (low-pass)", BiquadType::LowPass, false },
			{ "HP (high-pass)", BiquadType::HighPass, false },
			{ "BP (band-pass)", BiquadType::BandPass, false },
			{ "NO (notch)", BiquadType::Notch, false },
			{ "AP (all-pass)", BiquadType::AllPass, false },
			{ "LS (low shelf, corner Fc)", BiquadType::LowShelf, false },
			{ "HS (high shelf, corner Fc)", BiquadType::HighShelf, false },
			{ "LSC (low shelf)", BiquadType::LowShelf, true },
			{ "HSC (high shelf)", BiquadType::HighShelf, true },
		};

		QComboBox* typeCombo = new QComboBox(filterBox);
		for (const TypeEntry& entry : typeEntries)
		{
			typeCombo->addItem(entry.label);
			if (entry.type == biquad->type() && entry.centerFreq == biquad->shelfUsesCenterFreq())
				typeCombo->setCurrentIndex(typeCombo->count() - 1);
		}
		connect(typeCombo, &QComboBox::currentIndexChanged, this, [this, biquad](int comboIndex) {
			const TypeEntry& entry = typeEntries[comboIndex];
			biquad->setType(entry.type, entry.centerFreq);
			if (biquad->requiresWidth() && biquad->widthKind() == WidthKind::Default)
				biquad->setWidth(WidthKind::Q, 0.7071); // E-APO has no default width for PK/AP
			rebuildFilterUI(); // the set of shown fields differs per type
			onFilterChanged();
		});
		boxLayout->addWidget(typeCombo);

		boxLayout->addWidget(new QLabel("Fc:", filterBox));
		QDoubleSpinBox* fcSpin = new QDoubleSpinBox(filterBox);
		fcSpin->setRange(1.0, 48000.0); // beyond the drawn range: subsonic HP rumble filters and >24 kHz LP on 96 kHz setups exist
		fcSpin->setSingleStep(10.0);
		fcSpin->setSuffix(" Hz");
		fcSpin->setValue(biquad->fc());
		connect(fcSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, biquad](double value) {
			biquad->setFc(value);
			onFilterChanged();
		});
		boxLayout->addWidget(fcSpin);

		if (biquad->hasGain())
		{
			boxLayout->addWidget(new QLabel("Gain:", filterBox));
			QDoubleSpinBox* gainSpin = new QDoubleSpinBox(filterBox);
			gainSpin->setRange(-60.0, 60.0);
			gainSpin->setSingleStep(0.1);
			gainSpin->setSuffix(" dB");
			gainSpin->setValue(biquad->gain());
			connect(gainSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, biquad](double value) {
				biquad->setGain(value);
				onFilterChanged();
			});
			boxLayout->addWidget(gainSpin);
		}

		// Width: Q / bandwidth / shelf slope, labeled by how the profile specified it
		const WidthKind widthKind = biquad->widthKind();
		const char* widthLabel = widthKind == WidthKind::BandwidthOct ? "BW Oct:" : (widthKind == WidthKind::SlopeDb ? "Slope:" : "Q:");
		boxLayout->addWidget(new QLabel(widthLabel, filterBox));
		QDoubleSpinBox* widthSpin = new QDoubleSpinBox(filterBox);
		widthSpin->setDecimals(4);
		widthSpin->setSingleStep(0.1);
		if (biquad->requiresWidth())
			widthSpin->setRange(0.05, 100.0);
		else
		{
			widthSpin->setRange(0.0, 100.0);
			widthSpin->setSpecialValueText("default"); // 0 = E-APO's per-type default width
		}
		if (widthKind == WidthKind::SlopeDb)
		{
			widthSpin->setSuffix(" dB");
			widthSpin->setMaximum(12.0); // S = slope/12 must not exceed 1: steeper slopes make the RBJ alpha formula NaN (in E-APO too)
		}
		widthSpin->setValue(widthKind == WidthKind::Default ? 0.0 : biquad->width());
		connect(widthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, biquad, widthSpin](double value) {
			// Below the 4-decimal display resolution = zero. Qt's stepping accumulates float error and can land on
			// e.g. +5.6e-18 instead of 0, which displays as "0.0000" instead of "default" and would poison the math.
			if (value < 0.00005)
			{
				biquad->setWidth(WidthKind::Default, 0.0);
				if (value > 0.0)
					widthSpin->setValue(0.0); // snap to the real minimum; re-fires valueChanged, which then takes the value == 0 path
			}
			else // a fresh width on a "default" filter is a Q; otherwise keep the kind the profile used
				biquad->setWidth(biquad->widthKind() == WidthKind::Default ? WidthKind::Q : biquad->widthKind(), value);
			onFilterChanged();
		});
		boxLayout->addWidget(widthSpin);

		// Delete button
		QPushButton* deleteBtn = new QPushButton("Delete", filterBox);
		connect(deleteBtn, &QPushButton::clicked, this, [this, index]() {
			if (index >= 0 && static_cast<size_t>(index) < _filters.size())
			{
				_filters.erase(_filters.begin() + index);
				rebuildFilterUI();
				onFilterChanged();
			}
		});
		boxLayout->addStretch(1);
		boxLayout->addWidget(deleteBtn);
	}

	boxLayout->addStretch();
	layout->addWidget(filterBox);
}

QWidget* ProfileEditorWindow::createSpectrumControls()
{
	auto* container = new QWidget(this);
	auto* layout = new QHBoxLayout(container);
	layout->setContentsMargins(5, 2, 5, 2);

	const QSettings settings;
	auto* visibleCheck = new QCheckBox("Spectrum", container);
	visibleCheck->setToolTip("Shows what the default output device is playing, with the saved filters applied");
	visibleCheck->setChecked(settings.value(SpectrumVisibleKey, true).toBool());
	_spectrumControls = new SpectrumControls(container);
	_spectrumControls->layout()->setContentsMargins(0, 0, 0, 0);

	layout->addWidget(visibleCheck);
	layout->addWidget(_spectrumControls, 1);

	_spectrumTimer = new QTimer(this);
	_spectrumTimer->setInterval(33);
	connect(_spectrumTimer, &QTimer::timeout, this, &ProfileEditorWindow::updateSpectrum);

	connect(visibleCheck, &QCheckBox::toggled, this, [this](bool checked) {
		QSettings{}.setValue(SpectrumVisibleKey, checked);
		setSpectrumVisible(checked);
	});

	setSpectrumVisible(visibleCheck->isChecked());
	return container;
}

void ProfileEditorWindow::setSpectrumVisible(bool visible)
{
	_spectrumControls->setEnabled(visible);
	if (visible)
	{
		_spectrumSource.emplace();
		_spectrumTimer->start();
	}
	else
	{
		_spectrumTimer->stop();
		_spectrumSource.reset();
		_responseWidget->setSpectrum({}, {});
		_responseWidget->setSpectrumMessage({});
	}
}

void ProfileEditorWindow::updateSpectrum()
{
	_spectrumSource->update(_spectrumControls->smoothingOctaves(), _spectrumControls->fallSpeed());

	_responseWidget->setSpectrumMessage(_spectrumSource->errorText());
	if (_spectrumSource->errorText().isEmpty())
		_responseWidget->setSpectrum(_spectrumSource->frequencies(), _spectrumSource->levels());
	else
		_responseWidget->setSpectrum({}, {});
}

void ProfileEditorWindow::addFilter()
{
	// A default peaking filter; the type can be changed in the filter's row
	_filters.push_back(std::make_unique<BiquadFilter>(BiquadType::Peaking, false, 1000.0, 0.0, WidthKind::Q, 1.0, true));
	rebuildFilterUI();
	onFilterChanged();
}

bool ProfileEditorWindow::saveProfile()
{
	const auto contents = readConfigFile(_profilePath);
	if (!contents && QFileInfo::exists(_profilePath)) // A deleted profile is created again: there are no changes to lose
	{
		QMessageBox::critical(this, "Error", "Failed to save profile:\n" + contents.error());
		return false;
	}
	if (contents && configFileHash(*contents) != _fileHash)
	{
		const auto answer = QMessageBox::question(this, "Profile changed",
			"This profile was changed outside this program after it was opened here.\nOverwrite those changes?",
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (answer != QMessageBox::Yes)
			return false;
	}

	auto result = ProfileParser::saveProfile(_profilePath, _filters);
	if (!result.has_value())
	{
		QMessageBox::critical(this, "Error", "Failed to save profile:\n" + result.error());
		return false;
	}

	_fileHash = std::move(*result);
	_applyButton->setEnabled(false);
	return true;
}

void ProfileEditorWindow::applyChanges()
{
	(void)saveProfile(); // No message on success: the disabled button shows it
}

void ProfileEditorWindow::saveAndClose()
{
	if (!saveProfile())
		return;

	QMessageBox::information(this, "Success", "Profile saved successfully!");
	close();
}

void ProfileEditorWindow::onFilterChanged()
{
	_applyButton->setEnabled(true);
	_responseWidget->updateResponse();
}
