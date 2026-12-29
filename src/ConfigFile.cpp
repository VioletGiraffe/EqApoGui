#include "ConfigFile.h"

#include <QCryptographicHash>
#include <QFile>
#include <QSaveFile>
#include <QThread>

std::expected<QByteArray, QString> readConfigFile(const QString& filePath)
{
	// Another program can have the file locked for a moment while saving it
	QFile file(filePath);
	for (int attempt = 0; !file.open(QIODevice::ReadOnly); ++attempt)
	{
		if (attempt == 4)
			return std::unexpected("Failed to open " + filePath + " for reading: " + file.errorString());
		QThread::msleep(20);
	}

	QByteArray contents = file.readAll();
	if (file.error() != QFile::NoError)
		return std::unexpected("Error while reading " + filePath + ": " + file.errorString());

	return contents;
}

QByteArray configFileHash(const QByteArray& contents)
{
	return QCryptographicHash::hash(contents, QCryptographicHash::Sha256);
}

void setLineCommented(QByteArray& line, bool commented)
{
	if (commented)
		line.prepend('#');
	else
		line = line.sliced(line.indexOf('#') + 1).trimmed();
}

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
