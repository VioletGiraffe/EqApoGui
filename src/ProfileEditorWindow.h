#pragma once

#include "Filter.h"
#include "FrequencyResponseWidget.h"

#include <QByteArray>
#include <QMainWindow>

#include <vector>

class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

struct ProfileData;

class ProfileEditorWindow final : public QMainWindow {
public:
	// Opens the profile in a new modal editor window. If it can't be loaded, reports that to the user and opens no window.
	// devicePattern: the parameter of the Device line that applies to the profile, empty if there is none
	static void openProfile(const QString& profilePath, const QString& devicePattern, QWidget* parent);

private:
	ProfileEditorWindow(const QString& profilePath, const QString& devicePattern, ProfileData profile, QWidget* parent);

private slots:
	void addFilter();
	void saveProfile();
	void onFilterChanged();

private:
	void rebuildFilterUI();
	void createFilterWidget(QVBoxLayout* layout, IFilter* filter, int index);

private:
	const QString _profilePath;
	const QByteArray _fileHash; // Hash of the profile file as it was loaded
	std::vector<FilterUniquePtr> _filters;

	QScrollArea* _filterScrollArea = nullptr;
	QVBoxLayout* _filterListLayout = nullptr;
	FrequencyResponseWidget* _responseWidget = nullptr;
};
