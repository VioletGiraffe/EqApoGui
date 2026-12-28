#pragma once

#include <QByteArrayList>
#include <QString>

#include <expected>
#include <vector>

struct EqProfile {
	QString name;
	bool enabled;
};

struct PreampState {
	double gain = 0.0;
	bool enabled = false;
};

// The main config.txt. Only the lines of changed profiles and of the preamp are edited, all others are saved as they were loaded.
class EqApoConfig
{
public:
	// On failure, there are no profiles, and saveState() fails until the next successful load
	[[nodiscard]] std::expected<void, QString> reloadConfig() noexcept;

	[[nodiscard]] QString configFolder() const;
	[[nodiscard]] const std::vector<EqProfile>& profiles() const;
	[[nodiscard]] PreampState preamp() const;


	// Writes to the config folder only: reloadConfig() must follow, or the next saveState() removes the new profile from config.txt
	[[nodiscard]] std::expected<QString /* filepath */, QString> createNewProfile(const QString& name) noexcept;
	void setProfileEnabled(size_t index, bool enabled);
	void setPreampGain(double gain, bool enabled); // Requires a loaded config
	[[nodiscard]] std::expected<void, QString> saveState() noexcept;

private:
	const QString _configFolder = "C:/Program Files/EqualizerAPO/config";

	QByteArrayList _lines; // config.txt without line endings; raw bytes, because the file may contain text that isn't UTF-8

	std::vector<EqProfile> _profiles;
	std::vector<qsizetype> _profileLines; // Index in _lines for each item of _profiles

	PreampState _preampState;
	qsizetype _preampLine = -1; // Index in _lines, -1 when the config isn't loaded
};
