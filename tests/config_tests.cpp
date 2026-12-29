#include "testutils.h"

#include "EqApoConfig.h"
#include "OutputDevice.h"

#include <QDir>
#include <QStringList>

namespace {

void load(EqApoConfig& config)
{
	const auto result = config.reloadConfig();
	if (!result)
		FAIL(result.error().toStdString());
}

void save(EqApoConfig& config)
{
	const auto result = config.saveState();
	if (!result)
		FAIL(result.error().toStdString());
	REQUIRE(*result == EqApoConfig::SaveResult::Saved);
}

// "<name>" for every profile, with a "+" in front of the enabled ones
[[nodiscard]] QStringList profileStates(const EqApoConfig& config)
{
	QStringList states;
	for (const EqProfile& profile : config.profiles())
		states << (profile.enabled ? "+" : "") + profile.name;
	return states;
}

// The title of its section for every profile
[[nodiscard]] QStringList profileSections(const EqApoConfig& config)
{
	QStringList titles;
	for (const EqProfile& profile : config.profiles())
		titles << config.sections()[profile.section].title;
	return titles;
}

// The parameter of the Device line that applies to every profile
[[nodiscard]] QStringList profileDevices(const EqApoConfig& config)
{
	QStringList patterns;
	for (const EqProfile& profile : config.profiles())
		patterns << config.sections()[profile.section].devicePattern;
	return patterns;
}

// CD E0 is not valid UTF-8
const QByteArray ConfigWithOtherLines =
	"Device: Speakers\r\n"
	"\r\n"
	"# note \xCD\xE0\r\n"
	"Preamp: -6.75 dB\r\n"
	"  GraphicEQ: 25 0; 40 3  \r\n"
	"#Include: a.txt\r\n"
	"\tInclude: b \xCD.txt\r\n"
	"## x\r\n"
	"If: 1\r\n"
	"#Include: c.txt\r\n"
	"EndIf:\r\n";

}

TEST_CASE("Saving config.txt changes only the lines of the changed profiles and preamp", "[config]")
{
	const ConfigFolder folder;
	folder.write("config.txt", ConfigWithOtherLines);
	EqApoConfig config{ folder.path() };
	load(config);
	CHECK(folder.read("config.txt") == ConfigWithOtherLines);

	QByteArray expected = ConfigWithOtherLines;

	SECTION("Nothing changed")
	{
		save(config);
		CHECK(folder.read("config.txt") == expected);
	}

	SECTION("Profiles")
	{
		config.setProfileEnabled(0, true);
		config.setProfileEnabled(1, false);
		save(config);
		expected.replace("#Include: a.txt", "Include: a.txt").replace("\tInclude: b", "#\tInclude: b");
		CHECK(folder.read("config.txt") == expected);

		config.setProfileEnabled(0, false);
		config.setProfileEnabled(1, true);
		config.setProfileEnabled(2, false); // It already is
		save(config);
		expected.replace("Include: a.txt", "#Include: a.txt").replace("#\tInclude: b", "Include: b");
		CHECK(folder.read("config.txt") == expected);
	}

	SECTION("Preamp")
	{
		config.setPreampGain(-6.75, false);
		save(config);
		expected.replace("Preamp: -6.75 dB", "#Preamp: -6.75 dB");
		CHECK(folder.read("config.txt") == expected);

		config.setPreampGain(-3.5, false);
		save(config);
		expected.replace("#Preamp: -6.75 dB", "#Preamp: -3.5 dB");
		CHECK(folder.read("config.txt") == expected);

		config.setPreampGain(0, true);
		save(config);
		expected.replace("#Preamp: -3.5 dB", "Preamp: 0 dB");
		CHECK(folder.read("config.txt") == expected);
	}
}

TEST_CASE("config.txt with other line endings or a byte order mark", "[config]")
{
	const QByteArray contents = GENERATE(as<QByteArray>{},
		"\xEF\xBB\xBFPreamp: -5 dB\r\n#Include: a.txt\r\n",
		"Preamp: -5 dB\n#Include: a.txt\n",
		"Preamp: -5 dB\r\n#Include: a.txt",
		"Preamp: -5 dB\r\r\n#Include: a.txt\r\r\n");
	CAPTURE(contents);

	const ConfigFolder folder;
	folder.write("config.txt", contents);
	EqApoConfig config{ folder.path() };
	load(config);
	CHECK(config.preamp().gain == -5.0);
	CHECK(config.preamp().enabled);
	REQUIRE(profileStates(config) == QStringList{ "a.txt" });

	config.setProfileEnabled(0, true);
	save(config);
	CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\nInclude: a.txt\r\n");
}

TEST_CASE("The controlled preamp line", "[config]")
{
	const ConfigFolder folder;
	EqApoConfig config{ folder.path() };

	SECTION("The first active one of several")
	{
		folder.write("config.txt", "#Preamp: -1 dB\r\nPreamp: abc\r\nPreamp: 5e dB\r\nPreamp: -2,5- dB\r\nPreamp: -3 dB\r\n");
		load(config);
		CHECK(config.preamp().gain == -2.5);
		CHECK(config.preamp().enabled);

		config.setPreampGain(-4, true);
		save(config);
		CHECK(folder.read("config.txt") == "#Preamp: -1 dB\r\nPreamp: abc\r\nPreamp: 5e dB\r\nPreamp: -4 dB\r\nPreamp: -3 dB\r\n");
	}

	SECTION("The first one if none are active")
	{
		folder.write("config.txt", "#Preamp : -1,00 dB\r\n# Preamp: -2 dB\r\n");
		load(config);
		CHECK(config.preamp().gain == -1.0);
		CHECK_FALSE(config.preamp().enabled);

		config.setPreampGain(-1, true);
		save(config);
		CHECK(folder.read("config.txt") == "Preamp : -1,00 dB\r\n# Preamp: -2 dB\r\n");
	}

	SECTION("Without one, a disabled one is added at the top")
	{
		folder.write("config.txt", "Device: A\r\n#Include: a.txt\r\nInclude: b.txt\r\n");
		load(config);
		CHECK(config.preamp().gain == 0.0);
		CHECK_FALSE(config.preamp().enabled);

		config.setProfileEnabled(0, true);
		config.setProfileEnabled(1, false);
		save(config);
		CHECK(folder.read("config.txt") == "#Preamp: 0 dB\r\nDevice: A\r\nInclude: a.txt\r\n#Include: b.txt\r\n");
	}
}

TEST_CASE("config.txt with no-break spaces and inline expressions", "[config]")
{
	const ConfigFolder folder;
	folder.write("config.txt", "Preamp: -5`a` dB\r\nPreamp\u00A0:\u00A0-2 dB\r\nDevice\u00A0: X\r\n#\u00A0Include\u00A0:\u00A0a.txt\r\n");
	EqApoConfig config{ folder.path() };
	load(config);
	CHECK(config.preamp().gain == -2.0);
	CHECK(profileStates(config) == QStringList{ "a.txt" });
	CHECK(profileSections(config) == QStringList{ "Device\u00A0: X" });
	CHECK(profileDevices(config) == QStringList{ "X" });

	config.setPreampGain(-3, true);
	config.setProfileEnabled(0, true);
	save(config);
	CHECK(folder.read("config.txt") == "Preamp: -5`a` dB\r\nPreamp: -3 dB\r\nDevice\u00A0: X\r\n\u00A0Include\u00A0:\u00A0a.txt\r\n");
	load(config);
	CHECK(profileStates(config) == QStringList{ "+a.txt" });
}

TEST_CASE("Nothing is saved after a failed load of config.txt", "[config]")
{
	const ConfigFolder folder;
	EqApoConfig config{ folder.path() };

	SECTION("Never loaded")
	{
	}

	SECTION("Loaded before")
	{
		folder.write("config.txt", ConfigWithOtherLines);
		load(config);
		REQUIRE(QFile::remove(folder.filePath("config.txt")));
	}

	CHECK_FALSE(config.reloadConfig());
	CHECK(config.profiles().empty());
	CHECK_FALSE(config.saveState());
	CHECK_FALSE(QFile::exists(folder.filePath("config.txt")));

	folder.write("config.txt", ConfigWithOtherLines);
	CHECK_FALSE(config.saveState());
	CHECK(folder.read("config.txt") == ConfigWithOtherLines);

	load(config);
	config.setPreampGain(-6.75, false);
	save(config);
	CHECK(folder.read("config.txt") == QByteArray{ ConfigWithOtherLines }.replace("Preamp", "#Preamp"));
}

TEST_CASE("config.txt changed by another program is not overwritten", "[config]")
{
	const ConfigFolder folder;
	folder.write("config.txt", "Preamp: -5 dB\r\n#Include: a.txt\r\n");
	EqApoConfig config{ folder.path() };
	load(config);
	config.setProfileEnabled(0, true);
	save(config); // The app's own changes don't count

	const QByteArray changedConfig = "Preamp: -5 dB\r\nInclude: a.txt\r\nCopy: L=R\r\n";
	folder.write("config.txt", changedConfig);
	config.setProfileEnabled(0, false);
	const auto result = config.saveState();
	REQUIRE(result);
	CHECK(*result == EqApoConfig::SaveResult::FileChangedExternally);
	CHECK(folder.read("config.txt") == changedConfig);

	load(config);
	CHECK(profileStates(config) == QStringList{ "+a.txt" });
	config.setProfileEnabled(0, false);
	save(config);
	CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\n#Include: a.txt\r\nCopy: L=R\r\n");

	REQUIRE(QFile::remove(folder.filePath("config.txt")));
	CHECK_FALSE(config.saveState());
	CHECK_FALSE(QFile::exists(folder.filePath("config.txt")));
}

TEST_CASE("A failed save of config.txt leaves the file as it was and can be repeated", "[config]")
{
	const ConfigFolder folder;
	const QByteArray original = "Preamp: -5 dB\r\n#Include: a.txt\r\n";
	folder.write("config.txt", original);
	EqApoConfig config{ folder.path() };
	load(config);
	config.setProfileEnabled(0, true);

	FileHandle openFile = openWithoutDeleteSharing(folder.filePath("config.txt"));
	const bool saved = config.saveState().has_value();
	openFile.reset();

	CHECK_FALSE(saved);
	CHECK(folder.read("config.txt") == original);
	CHECK(QDir{ folder.path() }.entryList(QDir::Files | QDir::Hidden) == QStringList{ "config.txt" });

	save(config);
	CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\nInclude: a.txt\r\n");
}

TEST_CASE("Active Device and Channel lines divide the profiles into sections", "[config]")
{
	const ConfigFolder folder;
	EqApoConfig config{ folder.path() };

	SECTION("Devices with channels")
	{
		folder.write("config.txt",
			"#Include: top.txt\r\n"
			"Device: Speakers\r\n"
			"Include: a.txt\r\n"
			"#Device: Disabled\r\n"
			"device: Wrong case\r\n"
			"#Include: b.txt\r\n"
			"  Channel : L R\r\n"
			"Include: a.txt\r\n"
			"Device: Headphones\r\n"
			"#Include: c.txt\r\n");
		load(config);
		CHECK(profileStates(config) == QStringList{ "top.txt", "+a.txt", "b.txt", "+a.txt", "c.txt" });
		CHECK(profileSections(config) == QStringList{ "", "Device: Speakers", "Device: Speakers", "Device: Speakers, Channel : L R", "Device: Headphones" });
	}

	SECTION("A channel above all devices applies to every device without a channel of its own")
	{
		folder.write("config.txt",
			"Channel: L\r\n"
			"Include: a.txt\r\n"
			"Device: X\r\n"
			"Include: b.txt\r\n"
			"Channel: R\r\n"
			"Include: c.txt\r\n"
			"Device: Y\r\n"
			"Include: d.txt\r\n");
		load(config);
		CHECK(profileSections(config) == QStringList{ "Channel: L", "Device: X, Channel: L", "Device: X, Channel: R", "Device: Y, Channel: L" });
		CHECK(profileDevices(config) == QStringList{ "", "X", "X", "Y" });
	}
}

TEST_CASE("Creating a profile", "[config]")
{
	const ConfigFolder folder;
	EqApoConfig config{ folder.path() };

	SECTION("A new one is added disabled, and other lines are kept")
	{
		const QByteArray original = "Preamp: -5 dB\nInclude: \xCD.txt\nX";
		folder.write("config.txt", original);
		load(config);

		const auto result = config.createNewProfile("Новый");
		REQUIRE(result);
		CHECK(*result == folder.filePath("Новый.txt"));
		CHECK(folder.read("Новый.txt").isEmpty());
		CHECK(folder.read("config.txt") == original + "\r\n#Include: Новый.txt\r\n");

		load(config);
		REQUIRE(config.profiles().size() == 2);
		CHECK(config.profiles()[1].name == "Новый.txt");
		CHECK_FALSE(config.profiles()[1].enabled);
	}

	SECTION("An empty config.txt")
	{
		folder.write("config.txt", "");
		load(config);
		REQUIRE(config.createNewProfile("a.txt"));
		CHECK(folder.read("config.txt") == "#Include: a.txt\r\n");
	}

	SECTION("One that is already listed is not added again, and its file is kept")
	{
		const QByteArray original = "Preamp: -5 dB\r\nInclude: Foo.txt\r\n";
		folder.write("config.txt", original);
		folder.write("Foo.txt", "Preamp: -1 dB\r\n");
		load(config);
		REQUIRE(config.createNewProfile("foo"));
		REQUIRE(config.createNewProfile("FOO.TXT"));
		CHECK(folder.read("config.txt") == original);
		CHECK(folder.read("Foo.txt") == "Preamp: -1 dB\r\n");
	}

	SECTION("A file that exists but is not listed is added with its contents kept")
	{
		folder.write("config.txt", "Preamp: -5 dB\r\n");
		folder.write("a.txt", "Preamp: -1 dB\r\n");
		load(config);
		REQUIRE(config.createNewProfile("a"));
		CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\n#Include: a.txt\r\n");
		CHECK(folder.read("a.txt") == "Preamp: -1 dB\r\n");
	}

	SECTION("config.txt itself is refused")
	{
		const QByteArray original = "Preamp: -5 dB\r\n";
		folder.write("config.txt", original);
		load(config);
		for (const QString name : { "config", "Config.TXT", "./config" })
		{
			CAPTURE(name);
			CHECK_FALSE(config.createNewProfile(name));
		}
		CHECK(folder.read("config.txt") == original);
	}

	SECTION("If config.txt can't be saved, only a profile file that was there before is kept")
	{
		folder.write("config.txt", "Preamp: -5 dB\r\n");
		folder.write("old.txt", "");
		load(config);

		const FileHandle openFile = openWithoutDeleteSharing(folder.filePath("config.txt"));
		CHECK_FALSE(config.createNewProfile("new"));
		CHECK_FALSE(config.createNewProfile("old"));
		CHECK_FALSE(QFile::exists(folder.filePath("new.txt")));
		CHECK(QFile::exists(folder.filePath("old.txt")));
		CHECK(folder.read("config.txt") == "Preamp: -5 dB\r\n");
	}

	SECTION("Without config.txt, it fails and doesn't create the file")
	{
		CHECK_FALSE(config.createNewProfile("a"));
		CHECK_FALSE(QFile::exists(folder.filePath("config.txt")));
		CHECK_FALSE(QFile::exists(folder.filePath("a.txt")));
	}
}

TEST_CASE("Device patterns match like in E-APO", "[config]")
{
	const auto matches = [](const QString& pattern) {
		return matchesDevicePattern(pattern, "USB Audio DAC Speakers", "{0A1B2C3D-0000-1111-2222-333344445555}");
	};

	CHECK(matches("all"));
	CHECK(matches(" ALL "));
	CHECK(matches("USB Audio DAC Speakers"));
	CHECK(matches("speakers  usb")); // Any order and case
	CHECK(matches("peak")); // Part of a word
	CHECK(matches("Headphones; DAC"));
	CHECK(matches("Headphones;all;"));
	CHECK(matches("USB {0a1b2c3d-0000-1111-2222-333344445555}"));

	CHECK_FALSE(matches(""));
	CHECK_FALSE(matches(" ; "));
	CHECK_FALSE(matches("USB Headphones"));
	CHECK_FALSE(matches("all speakers")); // "all" is a normal word here
	CHECK_FALSE(matches("0a1b2c3d")); // The GUID needs a brace
	CHECK_FALSE(matches("USB {ffffffff-0000-1111-2222-333344445555}"));
}
