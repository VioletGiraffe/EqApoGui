#include "MainWindow.h"

#include <QApplication>

int main(int argc, char* argv[])
{
	QApplication app(argc, argv);
	// QSettings stores the settings under these names
	QApplication::setOrganizationName("VioletGiraffe");
	QApplication::setApplicationName("EqApoGui");

	MainWindow w{ "C:/Program Files/EqualizerAPO/config" };
	w.show();
	return app.exec();
}
