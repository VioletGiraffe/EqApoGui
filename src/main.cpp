#include "MainWindow.h"

#include <QApplication>

int main(int argc, char* argv[])
{
	QApplication app(argc, argv);
	MainWindow w{ "C:/Program Files/EqualizerAPO/config" };
	w.show();
	return app.exec();
}
