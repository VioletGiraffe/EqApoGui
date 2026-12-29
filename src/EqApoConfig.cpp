#include "EqApoConfig.h"
#include "ConfigFile.h"
#include "Filter.h"
#include "ProfileParser.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cassert>
#include <iterator>

EqApoConfig::EqApoConfig(const QString& configFolder) : _configFolder(configFolder)
{
}

std::expected<void, QString> EqApoConfig::reloadConfig() noexcept
{
	_lines.clear();
	_profiles.clear();
	_profileLines.clear();
	_sections = { ConfigSection{} };
	_preampState = {};
	_preampLine = -1;

	auto contents = readConfigFile(_configFolder + "/config.txt");
	if (!contents)
		return std::unexpected(contents.error());

	_fileHash = configFileHash(*contents);

	if (contents->startsWith("\xEF\xBB\xBF"))
		contents->remove(0, 3); // E-APO doesn't recognize the first line of a file with a BOM
	if (contents->endsWith('\n'))
		contents->chop(1);

	_lines = contents->split('\n');

	// The keys are matched like E-APO does: trimmed, case-sensitive, spaces allowed before ':', no-break ones too
	static const QRegularExpression reInclude(R"(^Include\s*:\s*(.+))", QRegularExpression::UseUnicodePropertiesOption);
	static const QRegularExpression reSectionStart(R"(^(Device|Channel)\s*:)", QRegularExpression::UseUnicodePropertiesOption);

	QString deviceLine; // The Device line that applies to the current line
	QString devicePattern; // Its parameter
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
			_profiles.emplace_back(includeMatch.captured(1).trimmed(), !isCommented, std::ssize(_sections) - 1);
			_profileLines.push_back(i);
		}
		else if (const auto sectionMatch = reSectionStart.match(cleanLine); sectionMatch.hasMatch() && !isCommented)
		{
			const bool isDevice = sectionMatch.captured(1) == "Device";
			if (isDevice)
			{
				deviceLine = cleanLine;
				devicePattern = cleanLine.mid(sectionMatch.capturedEnd()).trimmed();
			}
			else if (deviceLine.isEmpty())
				commonChannelLine = cleanLine;

			const QString channelLine = isDevice ? commonChannelLine : cleanLine;
			_sections.push_back({
				.title = deviceLine + (deviceLine.isEmpty() || channelLine.isEmpty() ? "" : ", ") + channelLine,
				.devicePattern = devicePattern
			});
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

const std::vector<ConfigSection>& EqApoConfig::sections() const
{
	return _sections;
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

	const QString filePath = configFolder() + "/" + fileName;
	const QString configFilePath = configFolder() + "/config.txt";
	auto contents = readConfigFile(configFilePath);
	if (!contents)
		return std::unexpected(contents.error());

	QFile file(filePath);
	const bool fileExisted = file.exists();
	if (fileExisted && QFileInfo{ filePath } == QFileInfo{ configFilePath }) // Not a comparison of the names: "Config" and "./config" are the same file
		return std::unexpected("config.txt is the main configuration, not a profile. Please choose another name.");
	if (!fileExisted && !file.open(QIODevice::WriteOnly))
		return std::unexpected("Failed to create file: " + file.errorString());
	file.close();

	const bool includeExists = std::find_if(_profiles.begin(), _profiles.end(), [&](const EqProfile& item) -> bool { return item.name.compare(fileName, Qt::CaseInsensitive) == 0; }) != _profiles.end();
	if (includeExists)
		return filePath; // Success and do nothing

	// Append the new config to config.txt as a commented Include so it appears in the UI
	if (!contents->isEmpty() && !contents->endsWith('\n'))
		*contents += "\r\n";
	*contents += "#Include: " + fileName.toUtf8() + "\r\n";
	if (const auto result = saveConfigFile(configFilePath, *contents); !result)
	{
		if (!fileExisted)
			file.remove();
		return std::unexpected(result.error());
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
	const auto currentContents = readConfigFile(filePath);
	if (!currentContents)
		return std::unexpected(currentContents.error());
	if (configFileHash(*currentContents) != _fileHash)
		return SaveResult::FileChangedExternally;

	const QByteArray contents = _lines.join("\r\n") + "\r\n";
	if (const auto result = saveConfigFile(filePath, contents); !result)
		return std::unexpected(result.error());

	_fileHash = configFileHash(contents);
	return SaveResult::Saved;
}
