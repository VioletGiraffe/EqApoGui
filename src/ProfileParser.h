#pragma once

#include "Filter.h"

#include <QByteArray>
#include <QString>

#include <expected>
#include <optional>
#include <vector>

struct ProfileData {
	std::vector<FilterUniquePtr> filters;
	QByteArray fileHash; // configFileHash() of the file it was read from
};

class ProfileParser {
public:
	// Parse a profile file and return filters
	// Returns an error if a line that affects the sound is malformed or not supported
	static std::expected<ProfileData, QString> parseProfile(const QString& filePath);

	// Writes the filters back to a profile file. Lines that were not changed since they were loaded keep their text.
	// Returns the hash of the written contents, see configFileHash().
	static std::expected<QByteArray, QString> saveProfile(const QString& filePath, const std::vector<FilterUniquePtr>& filters);

	// Preamp lines appear both in profile files and in the main config.txt - shared so both parse them identically.
	// isPreampLine: the line has the Preamp key; gain: empty if the value failed to parse.
	struct PreampLine {
		bool isPreampLine = false;
		std::optional<double> gain;
	};
	static PreampLine parsePreampLine(const QString& cleanLine);

private:
	static std::expected<FilterUniquePtr, QString> parseLine(const QByteArray& rawLine);
};
