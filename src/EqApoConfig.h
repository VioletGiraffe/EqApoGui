#pragma once

#include <QByteArrayList>
#include <QString>

#include <expected>
#include <vector>

struct EqProfile {
	QString name;
	bool enabled;
	qsizetype section; // Index in EqApoConfig::sections()
};

// Lines of config.txt that E-APO applies to the same devices and channels
struct ConfigSection {
	QString title; // Empty for the section above the first Device or Channel line
	QString devicePattern; // The parameter of the Device line that applies, empty if there is none
};

struct PreampState {
	double gain = 0.0;
	bool enabled = false;
};

// The main config.txt. Only the lines of changed profiles and of the preamp are edited, all others are saved as they were loaded.
class EqApoConfig
{
public:
	explicit EqApoConfig(const QString& configFolder);

	// On failure, there are no profiles, and saveState() fails until the next successful load
	[[nodiscard]] std::expected<void, QString> reloadConfig() noexcept;

	[[nodiscard]] QString configFolder() const;
	[[nodiscard]] const std::vector<EqProfile>& profiles() const;
	// Every active Device or Channel line starts a new section
	[[nodiscard]] const std::vector<ConfigSection>& sections() const;
	[[nodiscard]] PreampState preamp() const;


	// Requires the loaded config to match the file. Writes to the config folder only: reloadConfig() must follow.
	[[nodiscard]] std::expected<QString /* filepath */, QString> createNewProfile(const QString& name) noexcept;
	void setProfileEnabled(size_t index, bool enabled);
	void setPreampGain(double gain, bool enabled); // Requires a loaded config

	enum class SaveResult {
		Saved,
		FileChangedExternally // Nothing was written: config.txt is not as it was last loaded or saved, reloadConfig() is needed
	};
	[[nodiscard]] std::expected<SaveResult, QString> saveState() noexcept;

private:
	const QString _configFolder;

	QByteArrayList _lines; // config.txt without line endings; raw bytes, because the file may contain text that isn't UTF-8
	QByteArray _fileHash; // Hash of config.txt as it was last loaded or saved

	std::vector<EqProfile> _profiles;
	std::vector<qsizetype> _profileLines; // Index in _lines for each item of _profiles
	std::vector<ConfigSection> _sections;

	PreampState _preampState;
	qsizetype _preampLine = -1; // Index in _lines, -1 when the config isn't loaded
};
