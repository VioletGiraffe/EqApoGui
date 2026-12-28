#pragma once

#include "Filter.h"
#include "FrequencyResponseWidget.h"

#include <QMainWindow>

#include <vector>

class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

class ProfileEditorWindow final : public QMainWindow {
public:
	// Opens the profile in a new modal editor window. If it can't be loaded, reports that to the user and opens no window.
	static void openProfile(const QString& profilePath, QWidget* parent);

private:
	ProfileEditorWindow(const QString& profilePath, std::vector<FilterUniquePtr> filters, QWidget* parent);

private slots:
	void addFilter();
	void saveProfile();
	void onFilterChanged();

private:
	void rebuildFilterUI();
	void createFilterWidget(QVBoxLayout* layout, IFilter* filter, int index);

private:
	const QString _profilePath;
	std::vector<FilterUniquePtr> _filters;

	QScrollArea* _filterScrollArea = nullptr;
	QVBoxLayout* _filterListLayout = nullptr;
	FrequencyResponseWidget* _responseWidget = nullptr;
};
