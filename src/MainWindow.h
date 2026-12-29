#pragma once
#include "EqApoConfig.h"

#include <QMainWindow>

#include <vector>

class QAbstractButton;
class QButtonGroup;
class QCheckBox;
class QDoubleSpinBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QRadioButton;
class QScrollArea;
class QWidget;
class TextEditorWindow;

class MainWindow final : public QMainWindow {
public:
	explicit MainWindow(const QString& configFolder, QWidget* parent = nullptr);

private:
	void exitApplication(); // Unlike closing this window, also closes the text editors
	void showAboutDialog();
	void createNewConfig();
	void applyPreamp(double gain, bool enabled);
	// After the user turned a profile on or off. Turning one on turns off the others in its section, unless Ctrl is held.
	void applyProfileSelection(const QAbstractButton* changedButton, bool checked);
	void saveConfig();
	bool loadConfig(); // Reports a failure to the user
	void editConfigTxt();
	TextEditorWindow* editFile(const QString& fileName); // Returns null if the file can't be opened
	void filterProfiles(const QString& searchText);
	void focusSearch();

private:
	EqApoConfig _config;
	std::vector<QRadioButton*> profileButtons; // One per profile of _config, in the same order
	std::vector<QLabel*> sectionLabels; // One per section of _config, null for a section without a title or without profiles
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
