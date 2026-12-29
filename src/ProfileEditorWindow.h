#pragma once

#include "Filter.h"
#include "FrequencyResponseWidget.h"
#include "spectrum/SpectrumSource.h"

#include <QByteArray>
#include <QMainWindow>

#include <optional>
#include <vector>

class QCheckBox;
class QCloseEvent;
class QDoubleSpinBox;
class QPushButton;
class QScrollArea;
class QTimer;
class QVBoxLayout;
class QWidget;
class SpectrumControls;

struct ProfileData;

class ProfileEditorWindow final : public QMainWindow {
public:
	// Opens the profile in a new modal editor window. If it can't be loaded, reports that to the user and opens no window.
	// devicePattern: the parameter of the Device line that applies to the profile, empty if there is none
	static void openProfile(const QString& profilePath, const QString& devicePattern, QWidget* parent);

private:
	ProfileEditorWindow(const QString& profilePath, const QString& devicePattern, ProfileData profile, QWidget* parent);

protected:
	void closeEvent(QCloseEvent* event) override;

private slots:
	void addFilter();
	void applyChanges();
	void saveAndClose();
	void onFilterChanged();
	void updateSpectrum();

private:
	[[nodiscard]] bool saveProfile(); // Reports a failure to the user
	void rebuildFilterUI();
	QWidget* createSpectrumControls();
	void setSpectrumVisible(bool visible);
	void createFilterWidget(QVBoxLayout* layout, IFilter* filter, int index);

private:
	const QString _profilePath;
	QByteArray _fileHash; // Hash of the profile file as it was last loaded or saved
	std::vector<FilterUniquePtr> _filters;

	QPushButton* _applyButton = nullptr; // Enabled if there are unsaved changes
	QScrollArea* _filterScrollArea = nullptr;
	QVBoxLayout* _filterListLayout = nullptr;
	FrequencyResponseWidget* _responseWidget = nullptr;

	SpectrumControls* _spectrumControls = nullptr;
	QTimer* _spectrumTimer = nullptr;
	std::optional<SpectrumSource> _spectrumSource; // Exists only while the spectrum is visible: it captures audio all the time
};
