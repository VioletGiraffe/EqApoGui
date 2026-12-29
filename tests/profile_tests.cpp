#include "testutils.h"

#include "Filter.h"
#include "FrequencyResponseWidget.h"
#include "ProfileParser.h"

#include <QByteArrayList>

#include <cmath>
#include <limits>
#include <vector>

namespace {

struct ExpectedResponse {
	double sampleRate = 0.0;
	std::vector<double> gainsDb; // One per frequency
};

struct ProfileCase {
	QByteArray name;
	QByteArray profile;
	std::vector<ExpectedResponse> responses;
};

struct EapoResponses {
	std::vector<double> frequencies;
	std::vector<ProfileCase> cases;
};

[[nodiscard]] std::vector<double> parseNumbers(const QByteArrayList& texts)
{
	std::vector<double> numbers;
	for (const QByteArray& text : texts)
	{
		bool ok = false;
		numbers.push_back(text.toDouble(&ok));
		REQUIRE(ok);
	}
	return numbers;
}

// The format is described in the file
[[nodiscard]] EapoResponses loadEapoResponses()
{
	QFile file{ FIXTURES_DIR "eapo_responses.txt" };
	REQUIRE(file.open(QFile::ReadOnly | QFile::Text));

	EapoResponses data;
	for (const QByteArray& line : file.readAll().split('\n'))
	{
		if (line.startsWith("frequencies "))
			data.frequencies = parseNumbers(line.split(' ').mid(1));
		else if (line.startsWith('['))
			data.cases.push_back({ .name = line.mid(1).chopped(1) });
		else if (line.startsWith("= "))
		{
			std::vector<double> numbers = parseNumbers(line.split(' ').mid(1));
			const double sampleRate = numbers.front();
			numbers.erase(numbers.begin());
			REQUIRE(numbers.size() == data.frequencies.size());
			data.cases.back().responses.push_back({ .sampleRate = sampleRate, .gainsDb = std::move(numbers) });
		}
		else if (!data.cases.empty()) // Above the first case, there are only comments
			data.cases.back().profile += line + "\r\n";
	}
	return data;
}

[[nodiscard]] std::vector<FilterUniquePtr> loadProfile(const QString& filePath)
{
	auto profile = ProfileParser::parseProfile(filePath);
	if (!profile)
		FAIL(profile.error().toStdString());
	return std::move(profile->filters);
}

void checkResponses(const std::vector<FilterUniquePtr>& filters, const ProfileCase& expected, const std::vector<double>& frequencies)
{
	for (const auto& [sampleRate, gainsDb] : expected.responses)
	{
		const std::vector<double> actual = calculateFrequencyResponse(filters, frequencies, sampleRate);
		for (size_t i = 0; i < frequencies.size(); ++i)
		{
			CAPTURE(sampleRate, frequencies[i], actual[i], gainsDb[i]);
			CHECK(std::abs(actual[i] - gainsDb[i]) < 0.0001); // The stored values are rounded to four decimals
		}
	}
}

}

TEST_CASE("Loaded and rewritten profiles have the same response as in E-APO", "[profile]")
{
	const EapoResponses data = loadEapoResponses();
	REQUIRE(data.cases.size() > 50);

	const ConfigFolder folder;
	const QString filePath = folder.filePath("profile.txt");

	for (const ProfileCase& profileCase : data.cases)
	{
		INFO(profileCase.name.toStdString());
		REQUIRE(profileCase.responses.size() == 2);

		folder.write("profile.txt", profileCase.profile);
		const auto filters = loadProfile(filePath);
		checkResponses(filters, profileCase, data.frequencies);

		REQUIRE(ProfileParser::saveProfile(filePath, filters));
		CHECK(folder.read("profile.txt") == profileCase.profile);

		for (const auto& filter : filters)
			filter->loadedLine.reset(); // Every line is written as if it was changed
		REQUIRE(ProfileParser::saveProfile(filePath, filters));
		const QByteArray savedProfile = folder.read("profile.txt");
		INFO("Saved as: " << savedProfile.toStdString());
		const auto reloadedFilters = loadProfile(filePath);
		checkResponses(reloadedFilters, profileCase, data.frequencies);

		REQUIRE(ProfileParser::saveProfile(filePath, reloadedFilters));
		CHECK(folder.read("profile.txt") == savedProfile);
	}
}

TEST_CASE("Saving a profile keeps the lines that were not changed", "[profile]")
{
	// CD E0 is not valid UTF-8
	const QByteArray profile =
		"# Наушники: 100% # x\r\n"
		"#no space\r\n"
		"#\r\n"
		"\r\n"
		" \t\r\n"
		"Room \xCD\xE0 V5.20\r\n"
		"# \xCD\xE0\r\n"
		"  Preamp : -3,250 dB # note\r\n"
		"Filter  1: ON  PEQ      Fc   100.0 Hz  Gain  -6.0 dB  Q  2.00 # note\r\n"
		"#Filter 2: ON LSC Fc 80 Hz Gain 3 dB Q 0.7\r\n"
		"Filter 3: OFF LP Fc 1.250 Hz Gain 1 dB\r\n"
		"Filter 4: OFF PK Fc 100 Hz Gain 0 dB Q 0\r\n"
		"# GraphicEQ: 25 0; 40 3\r\n"
		"Filter 5: ON None\r\n"
		"\r\n";

	const ConfigFolder folder;
	const QString filePath = folder.filePath("profile.txt");

	SECTION("Nothing changed")
	{
		folder.write("profile.txt", profile);
		REQUIRE(ProfileParser::saveProfile(filePath, loadProfile(filePath)));
		CHECK(folder.read("profile.txt") == profile);
	}

	SECTION("One filter changed")
	{
		folder.write("profile.txt", profile);
		const auto filters = loadProfile(filePath);
		auto* filter = dynamic_cast<BiquadFilter*>(filters[8].get());
		REQUIRE(filter);

		filter->setGain(-6.5);
		REQUIRE(ProfileParser::saveProfile(filePath, filters));
		CHECK(folder.read("profile.txt") == QByteArray{ profile }.replace(
			"Filter  1: ON  PEQ      Fc   100.0 Hz  Gain  -6.0 dB  Q  2.00 # note", "Filter: ON PK Fc 100 Hz Gain -6.5 dB Q 2"));

		filter->setGain(-6.0);
		REQUIRE(ProfileParser::saveProfile(filePath, filters));
		CHECK(folder.read("profile.txt") == profile);
	}

	SECTION("Other line endings become Windows ones")
	{
		folder.write("profile.txt", "Preamp: -3.0 dB\n\n# a\r\r\nFilter 1: ON None");
		REQUIRE(ProfileParser::saveProfile(filePath, loadProfile(filePath)));
		CHECK(folder.read("profile.txt") == "Preamp: -3.0 dB\r\n\r\n# a\r\nFilter 1: ON None\r\n");
	}

	SECTION("An empty profile")
	{
		folder.write("profile.txt", "");
		REQUIRE(ProfileParser::saveProfile(filePath, loadProfile(filePath)));
		CHECK(folder.read("profile.txt").isEmpty());
	}
}

TEST_CASE("Turning a line of a profile on or off keeps the rest of its text", "[profile]")
{
	struct Lines { QByteArray loaded; QByteArray toggled; };
	const auto [loaded, toggled] = GENERATE(values<Lines>({
		{ "Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1", "#Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1" },
		{ " Preamp: -3.0 dB", "# Preamp: -3.0 dB" },
		{ "# Preamp: -3.0 dB", "Preamp: -3.0 dB" },
		{ " #  Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1 # OFF", "Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1 # OFF" },
		{ "\u00A0#\u00A0Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1", "\u00A0Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1" },
		{ "Filter 1:  OFF PEQ Fc 100.0 Hz Gain 3 dB Q 1 # note", "Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1 # note" },
		{ "#Filter 1: OFF PEQ Fc 100.0 Hz Gain 3 dB Q 1", "Filter 1: ON PEQ Fc 100.0 Hz Gain 3 dB Q 1" }
	}));
	CAPTURE(loaded);

	const ConfigFolder folder;
	const QString filePath = folder.filePath("profile.txt");
	folder.write("profile.txt", loaded + "\r\n");
	const auto filters = loadProfile(filePath);
	REQUIRE(filters.size() == 1);
	const bool enabled = filters[0]->isEnabled();

	filters[0]->setEnabled(!enabled);
	REQUIRE(ProfileParser::saveProfile(filePath, filters));
	CHECK(folder.read("profile.txt") == toggled + "\r\n");
	CHECK(loadProfile(filePath)[0]->isEnabled() == !enabled);

	filters[0]->setEnabled(enabled);
	REQUIRE(ProfileParser::saveProfile(filePath, filters));
	CHECK(folder.read("profile.txt") == loaded + "\r\n");
}

TEST_CASE("The first line of a profile with a byte order mark has no effect", "[profile]")
{
	const QByteArray profile = "\xEF\xBB\xBFPreamp: -5 dB\r\nPreamp: -1 dB\r\n";
	const ConfigFolder folder;
	const QString filePath = folder.filePath("profile.txt");
	folder.write("profile.txt", profile);

	const auto filters = loadProfile(filePath);
	REQUIRE(filters.size() == 2);
	CHECK(calculateFrequencyResponse(filters, { 1000.0 }, 48000.0) == std::vector<double>{ -1.0 });
	CHECK(filters[0]->displayName() == "[Ignored] Preamp: -5 dB");

	REQUIRE(ProfileParser::saveProfile(filePath, filters));
	CHECK(folder.read("profile.txt") == profile);
}

TEST_CASE("A line that is not valid UTF-8 is read in the ANSI encoding", "[profile]")
{
	const ConfigFolder folder;
	folder.write("profile.txt", "Filter: ON PK Fc 1\xA0" "234 Hz Gain 3 dB Q 1\r\n"); // A0 is a no-break space in the Windows encodings
	const auto filters = loadProfile(folder.filePath("profile.txt"));
	const auto* filter = dynamic_cast<BiquadFilter*>(filters.at(0).get());
	REQUIRE(filter);
	CHECK(filter->fc() == 1234.0);
}

TEST_CASE("A profile with an active line that the app can't represent is refused", "[profile]")
{
	const QByteArray line = GENERATE(as<QByteArray>{},
		"Channel: L",
		"Convolution: room.wav",
		"Copy: L=R",
		"Delay: 10 ms",
		"  Device : Speakers",
		"Else:",
		"ElseIf: 1",
		"EndIf:",
		"Eval: a=1",
		"GraphicEQ: 25 0; 40 3",
		"If: 1",
		"Include: other.txt",
		"LoudnessCorrection: State 1 ReferenceLevel 75 ReferenceOffset 0 Attenuation 1",
		"Stage: capture",
		"VSTPlugin: Library x.dll",
		"Filters: ON PK Fc 100 Hz Gain 3 dB Q 1",
		"Filter:ON  Nonesuch Fc 100 Hz",
		"Filter:\u00A0ON PK Fc 100 Hz Gain 3 dB Q 1",
		"Filter: ON\u00A0PK Fc 100 Hz Gain 3 dB Q 1",
		"Filter: `state` PK Fc 100 Hz Gain 3 dB Q 1",
		"Filter: ON `type` Fc 100 Hz Gain 3 dB Q 1",
		"Filter: ON IIR Order 2 Coefficients 1 0 0 1 0 0",
		"Filter: ON pk Fc 100 Hz Gain 3 dB Q 1",
		"Filter: ON PK Gain 3 dB Q 1",
		"Filter: ON PK Fc 100 Hz Q 1",
		"Filter: ON PK Fc 100 Hz Gain 3 dB",
		"Filter: ON PK Fc 100 Hz Gain 3 dB Q 0",
		"Filter: ON AP Fc 100 Hz",
		"Filter: ON LS Fc 100 Hz",
		"Filter: ON AP Fc 100 Hz BW Oct 0",
		"Filter: ON LS `slope` Fc 100 Hz Gain 3 dB",
		"Preamp: `a` dB",
		"Preamp: -5`a` dB",
		"Preamp: - dB",
		"Preamp: 5e dB");
	CAPTURE(line);

	const ConfigFolder folder;
	const QByteArray filter = "Filter: ON PK Fc 1000 Hz Gain 3 dB Q 1\r\n";
	folder.write("profile.txt", filter + line + "\r\n");
	CHECK_FALSE(ProfileParser::parseProfile(folder.filePath("profile.txt")));

	folder.write("profile.txt", filter + "# " + line + "\r\n");
	CHECK(loadProfile(folder.filePath("profile.txt")).size() == 2);
}

TEST_CASE("A profile that doesn't exist is an error", "[profile]")
{
	CHECK_FALSE(ProfileParser::parseProfile(ConfigFolder{}.filePath("profile.txt")));
}

TEST_CASE("The dB axis of the response curve", "[profile]")
{
	const auto axis = [](std::vector<double> response) {
		const DbRange range = visibleDbRange(response);
		return std::vector{ range.min, range.max };
	};

	// Covers the curve and starts at a multiple of 3 dB
	CHECK(axis({ 0.0, 5.2, -7.1 }) == std::vector{ -9.0, 6.0 });
	CHECK(axis({ -12.0, 4.0 }) == std::vector{ -12.0, 4.0 });

	// At least 6 dB high
	CHECK(axis({ 0.0, 0.0 }) == std::vector{ -3.0, 3.0 });
	CHECK(axis({ -4.0, -4.0 }) == std::vector{ -6.0, 0.0 });
	CHECK(axis({}) == std::vector{ -3.0, 3.0 });

	// The slope of a filter doesn't stretch it further than to -24 dB, or 24 dB below the highest point if that is below 0
	CHECK(axis({ 4.0, 0.0, -70.0 }) == std::vector{ -24.0, 4.0 });
	CHECK(axis({ -30.0, -90.0 }) == std::vector{ -54.0, -30.0 });
	CHECK(axis({ 40.0, 0.0 }) == std::vector{ 0.0, 40.0 }); // A high boost doesn't hide the rest

	const double infinity = std::numeric_limits<double>::infinity();
	CHECK(axis({ 3.0, -infinity, std::numeric_limits<double>::quiet_NaN(), -3.0 }) == std::vector{ -3.0, 3.0 });
}
