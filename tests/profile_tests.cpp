#include "testutils.h"

#include "Filter.h"
#include "ProfileParser.h"

#include <QByteArrayList>

#include <cmath>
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

TEST_CASE("Loaded and saved profiles have the same response as in E-APO", "[profile]")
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
		const QByteArray savedProfile = folder.read("profile.txt");
		INFO("Saved as: " << savedProfile.toStdString());
		const auto reloadedFilters = loadProfile(filePath);
		checkResponses(reloadedFilters, profileCase, data.frequencies);

		REQUIRE(ProfileParser::saveProfile(filePath, reloadedFilters));
		CHECK(folder.read("profile.txt") == savedProfile);
	}
}

TEST_CASE("Saving a profile keeps comments and ignored or disabled lines in their order", "[profile]")
{
	const QByteArray profile =
		"# Наушники: 100% # x\r\n"
		"Room EQ V5.20\r\n"
		"Notes: 50% # x\r\n"
		"Preamp: -3.25 dB\r\n"
		"Filter: ON PK Fc 100 Hz Gain -6 dB Q 2\r\n"
		"# Filter: ON LSC Fc 80 Hz Gain 3 dB Q 0.7\r\n"
		"# Filter: ON HS 6 dB Fc 8000.5 Hz Gain 1.125 dB\r\n"
		"# GraphicEQ: 25 0; 40 3\r\n"
		"Filter: ON None\r\n"
		"Filter  3: OFF PK Fc 100 Hz Gain 0 dB Q 0\r\n"
		"Filter: OFF PK Fc `frequency` Hz Gain 3 dB Q 1\r\n"
		"# Filter 4: ON IIR Order 1 Coefficients 1 0 1 0\r\n"
		"# Preamp: 2 dB\r\n"
		"Filter: ON NO Fc 60.1250 Hz BW Oct 0.5\r\n";

	const ConfigFolder folder;
	folder.write("profile.txt", profile);
	const QString filePath = folder.filePath("profile.txt");
	REQUIRE(ProfileParser::saveProfile(filePath, loadProfile(filePath)));
	CHECK(folder.read("profile.txt") == profile);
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
		"Preamp: 1-2 dB");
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
