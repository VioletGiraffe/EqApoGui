#pragma once
#include "EqApoConfig.h"

#include <QMainWindow>

#include <vector>

class QButtonGroup;
class QCheckBox;
class QDoubleSpinBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QRadioButton;
class QScrollArea;
class QWidget;

class MainWindow final : public QMainWindow {
public:
	MainWindow(QWidget* parent = nullptr);

private:
	void createNewConfig();
	void applyPreamp();
	void applyProfileSelection();
	void saveConfig();
	bool loadConfig(); // Reports a failure to the user
	void editConfigTxt();
	void editFile(QString fileName);
	void filterProfiles(const QString& searchText);
	void focusSearch();

private:
	EqApoConfig _config;
	std::vector<QRadioButton*> profileButtons;
	bool _saveProblemPending = false; // saveConfig() has queued a message about a failed save or an external change

	QCheckBox* preampCheck = nullptr;
	QDoubleSpinBox* preampSpin = nullptr;

	QButtonGroup* profileButtonGroup = nullptr;
	QGridLayout* scrollLayout = nullptr;
	QScrollArea* scrollArea = nullptr;

	QWidget* searchWidget = nullptr;
	QLineEdit* searchEdit = nullptr;
	QLabel* searchResultLabel = nullptr;
};
