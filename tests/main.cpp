#define NO_TEST_MAIN
#include "3rdparty/catch2/test_main.hpp"
#include "utility/interactive_diagnostics.hpp"

#include <QApplication>

int main(int argc, char* argv[])
{
	disableInteractiveDiagnostics(); // runCatchSession() does it too late for QApplication
	qputenv("QT_QPA_PLATFORM", "offscreen"); // No window may appear on the screen
	QApplication app{ argc, argv };
	return runCatchSession(argc, argv);
}
