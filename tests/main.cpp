#define NO_TEST_MAIN
#include "3rdparty/catch2/test_main.hpp"
#include "utility/interactive_diagnostics.hpp"

#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>

int main(int argc, char* argv[])
{
	disableInteractiveDiagnostics(); // runCatchSession() does it too late for QApplication
	qputenv("QT_QPA_PLATFORM", "offscreen"); // No window may appear on the screen
	QApplication app{ argc, argv };

	// The app's settings go to a temporary folder instead of the registry
	const QTemporaryDir settingsFolder;
	if (!settingsFolder.isValid())
		return 1;
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsFolder.path());
	QApplication::setOrganizationName("EqApoGuiTests");

	return runCatchSession(argc, argv);
}
