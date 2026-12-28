#include "ConfigFile.h"

#include <QSaveFile>
#include <QThread>

std::expected<void, QString> saveConfigFile(const QString& filePath, const QByteArray& contents)
{
	// The file cannot be replaced while another program, such as E-APO, has it open: retries for a moment
	QString error;
	for (int attempt = 0; attempt < 5; ++attempt)
	{
		if (attempt > 0)
			QThread::msleep(20);

		QSaveFile file(filePath);
		if (file.open(QIODevice::WriteOnly))
		{
			file.write(contents);
			if (file.commit()) // Also reports a failed write
				return {};
		}
		error = file.errorString();
	}

	return std::unexpected("Failed to save " + filePath + ": " + error);
}
