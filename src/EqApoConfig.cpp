#include "EqApoConfig.h"
#include "ConfigFile.h"
#include "Filter.h"
#include "ProfileParser.h"

#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <QThread>

#include <algorithm>
#include <cassert>

static bool tryOpenFile(QFile& file, QIODevice::OpenMode mode)
{
	for (int attempt = 0; attempt < 5; ++attempt)
	{
		if (file.open(mode))
			return true;
		QThread::msleep(20);
	}
	return false;
}

static std::expected<QByteArray, QString> readFile(const QString& filePath)
{
	QFile file(filePath);
	if (!tryOpenFile(file, QIODevice::ReadOnly))
		return std::unexpected("Failed to open " + filePath + " for reading: " + file.errorString());

	QByteArray contents = file.readAll();
	if (file.error() != QFile::NoError)
		return std::unexpected("Error while reading " + filePath + ": " + file.errorString());

	return contents;
}

static QByteArray hashOf(const QByteArray& contents)
{
	return QCryptographicHash::hash(contents, QCryptographicHash::Sha256);
}

// Comments the line out or uncomments it. Requires that the line isn't in the requested state yet.
static void setLineCommented(QByteArray& line, bool commented)
{
	if (commented)
		line.prepend('#');
	else
		line = line.trimmed().mid(1).trimmed();
}

std::expected<void, QString> EqApoConfig::reloadConfig() noexcept
{
	_lines.clear();
	_profiles.clear();
	_profileLines.clear();
	_sectionTitles = { QString{} };
	_preampState = {};
	_preampLine = -1;

	auto contents = readFile(_configFolder + "/config.txt");
	if (!contents)
		return std::unexpected(contents.error());

	_fileHash = hashOf(*contents);

	if (contents->startsWith("\xEF\xBB\xBF"))
		contents->remove(0, 3); // E-APO doesn't recognize the first line of a file with a BOM
	if (contents->endsWith('\n'))
		contents->chop(1);

	_lines = contents->split('\n');

	// The keys are matched like E-APO does: trimmed, case-sensitive, spaces allowed before ':'
	static const QRegularExpression reInclude(R"(^Include\s*:\s*(.+))");
	static const QRegularExpression reSectionStart(R"(^(Device|Channel)\s*:)");

	QString deviceLine; // The Device line that applies to the current line
	QString commonChannelLine; // The last Channel line above all Device lines: it applies to every device that has no Channel line of its own

	for (qsizetype i = 0; i < _lines.size(); ++i)
	{
		QByteArray& line = _lines[i];
		while (line.endsWith('\r'))
			line.chop(1);

		const QByteArray trimmedLine = line.trimmed();
		const bool isCommented = trimmedLine.startsWith('#');
		const QString cleanLine = QString::fromUtf8(isCommented ? trimmedLine.mid(1) : trimmedLine).trimmed();

		if (const auto preamp = ProfileParser::parsePreampLine(cleanLine); preamp.gain.has_value())
		{
			// With several preamp lines, the first active one is used, or the first one if none are active
			if (_preampLine < 0 || (!isCommented && !_preampState.enabled))
			{
				_preampState = { .gain = *preamp.gain, .enabled = !isCommented };
				_preampLine = i;
			}
		}
		else if (const auto includeMatch = reInclude.match(cleanLine); includeMatch.hasMatch())
		{
			_profiles.emplace_back(includeMatch.captured(1).trimmed(), !isCommented, _sectionTitles.size() - 1);
			_profileLines.push_back(i);
		}
		else if (const auto sectionMatch = reSectionStart.match(cleanLine); sectionMatch.hasMatch() && !isCommented)
		{
			const bool isDevice = sectionMatch.captured(1) == "Device";
			if (isDevice)
				deviceLine = cleanLine;
			else if (deviceLine.isEmpty())
				commonChannelLine = cleanLine;

			const QString channelLine = isDevice ? commonChannelLine : cleanLine;
			_sectionTitles.push_back(deviceLine + (deviceLine.isEmpty() || channelLine.isEmpty() ? "" : ", ") + channelLine);
		}
	}

	if (_preampLine < 0)
	{
		// At the top: a Device or Channel line would limit a preamp below it to that device or channel
		_lines.prepend("#Preamp: 0 dB");
		_preampLine = 0;
		for (qsizetype& lineIndex : _profileLines)
			++lineIndex;
	}

	return {}; // Success
}

QString EqApoConfig::configFolder() const
{
	return _configFolder;
}

const std::vector<EqProfile>& EqApoConfig::profiles() const
{
	return _profiles;
}

const QStringList& EqApoConfig::sectionTitles() const
{
	return _sectionTitles;
}

PreampState EqApoConfig::preamp() const
{
	return _preampState;
}

std::expected<QString, QString> EqApoConfig::createNewProfile(const QString& name) noexcept
{
	QString fileName = name;
	if (!fileName.endsWith(".txt", Qt::CaseInsensitive))
		fileName += ".txt";

	QString filePath = configFolder() + "/" + fileName;

	{
		QFile file(filePath);
		if (!file.exists())
		{
			if (!file.open(QIODevice::WriteOnly))
				return std::unexpected("Failed to create file: " + file.errorString());
		}
	}

	// Append the new config to config.txt as a commented Include so it appears in the UI
	{
		QFile cfg(configFolder() + "/config.txt");
		if (!tryOpenFile(cfg, QIODevice::ReadWrite))
			return std::unexpected("Failed to open config.txt for appending: " + cfg.errorString());

		const QString includeLine = QString("#Include: %1\r\n").arg(fileName);

		const bool includeExists = std::find_if(_profiles.begin(), _profiles.end(), [&](const EqProfile& item) -> bool { return item.name.compare(fileName, Qt::CaseInsensitive) == 0; }) != _profiles.end();
		if (includeExists)
			return filePath; // Success and do nothing

		const bool lastLineUnterminated = cfg.size() > 0 && cfg.seek(cfg.size() - 1) && cfg.peek(1) != "\n";
		cfg.seek(cfg.size());
		cfg.write((lastLineUnterminated ? "\r\n" : "") + includeLine.toUtf8());
		if (cfg.error() != QFile::NoError)
			return std::unexpected("Failed to write to config.txt: " + cfg.errorString());
	}

	return filePath; // success
}

void EqApoConfig::setProfileEnabled(size_t index, bool enabled)
{
	if (_profiles[index].enabled == enabled)
		return;

	setLineCommented(_lines[_profileLines[index]], !enabled);
	_profiles[index].enabled = enabled;
}

void EqApoConfig::setPreampGain(double gain, bool enabled)
{
	assert(_preampLine >= 0);

	QByteArray& line = _lines[_preampLine];
	if (gain != _preampState.gain)
		line = (enabled ? "" : "#") + PreampFilter{ gain }.toConfigLine().toUtf8();
	else if (enabled != _preampState.enabled)
		setLineCommented(line, !enabled);

	_preampState = { .gain = gain, .enabled = enabled };
}

std::expected<EqApoConfig::SaveResult, QString> EqApoConfig::saveState() noexcept
{
	if (_preampLine < 0)
		return std::unexpected("config.txt was not loaded, so it can't be saved without losing its contents.");

	const QString filePath = _configFolder + "/config.txt";
	const auto currentContents = readFile(filePath);
	if (!currentContents)
		return std::unexpected(currentContents.error());
	if (hashOf(*currentContents) != _fileHash)
		return SaveResult::FileChangedExternally;

	const QByteArray contents = _lines.join("\r\n") + "\r\n";
	if (const auto result = saveConfigFile(filePath, contents); !result)
		return std::unexpected(result.error());

	_fileHash = hashOf(contents);
	return SaveResult::Saved;
}
