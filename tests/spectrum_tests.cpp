#include "testutils.h"

#include "spectrum/SpectrumAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <span>
#include <vector>

namespace {

constexpr double DefaultSmoothing = 1.0 / 24.0;

// Stereo sine that lasts long enough to fill every FFT window
[[nodiscard]] std::vector<float> stereoSine(uint32_t sampleRate, double frequency, double leftAmplitude, double rightAmplitude, double seconds = 1.5)
{
	std::vector<float> samples;
	for (int i = 0; i < static_cast<int>(seconds * sampleRate); ++i)
	{
		const double value = std::sin(2.0 * std::numbers::pi * frequency * i / sampleRate);
		samples.push_back(static_cast<float>(leftAmplitude * value));
		samples.push_back(static_cast<float>(rightAmplitude * value));
	}
	return samples;
}

[[nodiscard]] std::vector<double> spectrumOf(const std::vector<float>& samples, uint32_t sampleRate, uint32_t channelCount, double smoothing = DefaultSmoothing)
{
	SpectrumAnalyzer analyzer{ sampleRate, channelCount };
	analyzer.pushSamples(samples);
	return analyzer.computeSpectrumDb(smoothing);
}

[[nodiscard]] double maxDifference(const std::vector<double>& a, const std::vector<double>& b)
{
	REQUIRE(a.size() == b.size());
	double difference = 0.0;
	for (size_t i = 0; i < a.size(); ++i)
		difference = std::max(difference, std::abs(a[i] - b[i]));
	return difference;
}

[[nodiscard]] double levelAt(const SpectrumAnalyzer& analyzer, const std::vector<double>& spectrum, double frequency)
{
	const auto point = std::ranges::lower_bound(analyzer.frequencies(), frequency);
	REQUIRE(point != analyzer.frequencies().end());
	return spectrum[point - analyzer.frequencies().begin()];
}

} // namespace

TEST_CASE("Spectrum: a tone peaks at its frequency and its level", "[spectrum]")
{
	for (const uint32_t sampleRate : { 16000u, 44100u, 48000u, 96000u, 192000u })
	{
		SpectrumAnalyzer analyzer{ sampleRate, 2 };
		// The last tones are around the frequencies where one FFT takes over from another
		for (const double frequency : { 100.0, 440.0, 1000.0, 3333.0, 7000.0, 16000.0, 21000.0, 320.0, 375.0, 430.0, 1300.0, 1500.0, 1700.0 })
		{
			if (frequency > sampleRate * 0.45)
				continue;

			CAPTURE(sampleRate, frequency);
			analyzer.pushSamples(stereoSine(sampleRate, frequency, 0.1, 0.1));
			const std::vector<double>& spectrum = analyzer.computeSpectrumDb(DefaultSmoothing);

			const auto peak = std::ranges::max_element(spectrum);
			CHECK(*peak < -19.9);
			// Just above the takeover, the shorter FFT spreads a tone a little wider than the smoothing, most at low sample rates
			CHECK(*peak > (sampleRate < 44100 ? -21.5 : -21.0));
			CHECK(std::abs(std::log2(analyzer.frequencies()[peak - spectrum.begin()] / frequency)) < 1.0 / 48.0);

			// Nothing but the tone: no point more than half an octave away comes close to it
			for (size_t i = 0; i < spectrum.size(); ++i)
			{
				if (std::abs(std::log2(analyzer.frequencies()[i] / frequency)) > 0.5)
					REQUIRE(spectrum[i] < -80.0);
			}
		}
	}
}

TEST_CASE("Spectrum: bass tones have the right level although the FFT spreads them wider than the smoothing", "[spectrum]")
{
	for (const uint32_t sampleRate : { 16000u, 44100u, 48000u, 192000u })
	{
		for (const double frequency : { 20.0, 25.3, 30.0, 41.2, 55.0, 61.7, 80.0, 98.0, 110.0, 130.0 })
		{
			CAPTURE(sampleRate, frequency);
			SpectrumAnalyzer analyzer{ sampleRate, 2 };
			analyzer.pushSamples(stereoSine(sampleRate, frequency, 1.0, 1.0));
			const std::vector<double>& spectrum = analyzer.computeSpectrumDb(DefaultSmoothing);
			CHECK(std::ranges::max(spectrum) > -0.7);
			CHECK(std::ranges::max(spectrum) < 0.1);

			if (frequency >= 30.0) // Still narrow enough to separate notes half an octave apart
				CHECK(levelAt(analyzer, spectrum, frequency * std::numbers::sqrt2) < -50.0);
		}
	}
}

TEST_CASE("Spectrum: the frequency axis", "[spectrum]")
{
	const SpectrumAnalyzer analyzer{ 48000, 2 };
	CHECK(analyzer.frequencies().front() == SpectrumAnalyzer::MinFrequency);
	CHECK(analyzer.frequencies().back() <= SpectrumAnalyzer::MaxFrequency);
	CHECK(analyzer.frequencies().back() > 0.99 * SpectrumAnalyzer::MaxFrequency);

	// A headset in call mode
	CHECK(SpectrumAnalyzer{ 16000, 1 }.frequencies().back() <= 8000.0);
}

TEST_CASE("Spectrum: noise has no steps where one FFT takes over from another", "[spectrum]")
{
	std::mt19937 random{ 1 };
	std::vector<double> energy;
	SpectrumAnalyzer analyzer{ 48000, 2 };
	static constexpr int Rounds = 200;
	for (int round = 0; round < Rounds; ++round)
	{
		std::vector<float> noise(2 * 32768);
		std::ranges::generate(noise, [&] { return static_cast<float>(random() / 4294967296.0 - 0.5); });
		analyzer.pushSamples(noise);

		const std::vector<double>& spectrum = analyzer.computeSpectrumDb(DefaultSmoothing);
		energy.resize(spectrum.size());
		for (size_t i = 0; i < spectrum.size(); ++i)
			energy[i] += std::pow(10.0, spectrum[i] / 10.0) / Rounds;
	}

	// White noise has the same energy per Hz everywhere: 1/12 of the full scale squared, relative to the 1/2 of a sine, over 24 kHz
	const double octaves = std::exp2(DefaultSmoothing / 2.0) - std::exp2(-DefaultSmoothing / 2.0);
	for (size_t i = 0; i < energy.size(); ++i)
	{
		const double frequency = analyzer.frequencies()[i];
		if (frequency < 150.0 || frequency > 23600.0) // The smoothing is wider there, or reaches beyond half the sample rate
			continue;

		const double expected = 1.0 / 6.0 * frequency * octaves / 24000.0;
		CAPTURE(frequency);
		REQUIRE(std::abs(10.0 * std::log10(energy[i] / expected)) < 1.0);
	}
}

TEST_CASE("Spectrum: channels are combined by energy", "[spectrum]")
{
	static constexpr double Frequency = 1000.0;
	const std::vector<double> inPhase = spectrumOf(stereoSine(48000, Frequency, 0.5, 0.5), 48000, 2);
	const auto peak = std::ranges::max_element(inPhase) - inPhase.begin();
	CHECK(inPhase[peak] == Approx(-6.02).margin(0.5));

	CHECK(maxDifference(inPhase, spectrumOf(stereoSine(48000, Frequency, 0.5, -0.5), 48000, 2)) < 0.01);

	const std::vector<double> leftOnly = spectrumOf(stereoSine(48000, Frequency, 0.5, 0.0), 48000, 2);
	const std::vector<double> rightOnly = spectrumOf(stereoSine(48000, Frequency, 0.0, 0.5), 48000, 2);
	CHECK(leftOnly[peak] == Approx(inPhase[peak] - 3.01).margin(0.01));
	CHECK(rightOnly[peak] == Approx(inPhase[peak] - 3.01).margin(0.01));

	// A quarter of a period apart
	std::vector<float> shifted = stereoSine(48000, Frequency, 0.5, 0.5);
	for (size_t i = 0; i + 24 < shifted.size(); i += 2)
		shifted[i] = shifted[i + 24];
	CHECK(spectrumOf(shifted, 48000, 2)[peak] == Approx(inPhase[peak]).margin(0.05));

	// The same sound on devices with other channel counts: mono, and the last two or the odd channel of several
	const std::vector<float> stereo = stereoSine(48000, Frequency, 0.5, 0.5);
	std::vector<float> mono, lastPairOfSix, lastOfThree;
	for (size_t i = 0; i < stereo.size(); i += 2)
	{
		mono.push_back(stereo[i]);
		lastPairOfSix.insert(lastPairOfSix.end(), { 0.0f, 0.0f, 0.0f, 0.0f, stereo[i], stereo[i + 1] });
		lastOfThree.insert(lastOfThree.end(), { 0.0f, 0.0f, stereo[i] });
	}
	CHECK(spectrumOf(mono, 48000, 1)[peak] == Approx(inPhase[peak]).margin(0.01));
	CHECK(spectrumOf(lastPairOfSix, 48000, 6)[peak] == Approx(inPhase[peak]).margin(0.01));
	CHECK(spectrumOf(lastOfThree, 48000, 3)[peak] == Approx(leftOnly[peak]).margin(0.01));
}

TEST_CASE("Spectrum: the most recent audio is analyzed in whatever sizes it arrives", "[spectrum]")
{
	const std::vector<float> samples = stereoSine(48000, 700.0, 0.5, 0.3, 2.0);
	const std::vector<double> expected = spectrumOf(samples, 48000, 2);

	SpectrumAnalyzer analyzer{ 48000, 2 };
	std::span<const float> rest = samples;
	for (size_t frames = 1; !rest.empty(); frames = frames * 7 % 5003)
	{
		const size_t count = std::min(frames * 2, rest.size());
		analyzer.pushSamples(rest.first(count));
		rest = rest.subspan(count);
	}
	CHECK(maxDifference(analyzer.computeSpectrumDb(DefaultSmoothing), expected) < 0.001);

	analyzer.pushSamples({});
	CHECK(maxDifference(analyzer.computeSpectrumDb(DefaultSmoothing), expected) < 0.001);

	analyzer.pushSamples(std::vector<float>(2 * 32768));
	CHECK(std::ranges::all_of(analyzer.computeSpectrumDb(DefaultSmoothing), [](double level) { return level < SpectrumAnalyzer::MinLevelDb + 0.001; }));
}

TEST_CASE("Spectrum: treble disappears sooner than bass after the sound stops", "[spectrum]")
{
	SpectrumAnalyzer analyzer{ 48000, 2 };
	std::vector<float> samples = stereoSine(48000, 100.0, 0.4, 0.4);
	const std::vector<float> midrange = stereoSine(48000, 750.0, 0.3, 0.3);
	const std::vector<float> treble = stereoSine(48000, 6000.0, 0.3, 0.3);
	for (size_t i = 0; i < samples.size(); ++i)
		samples[i] += midrange[i] + treble[i];
	analyzer.pushSamples(samples);

	const auto pushSilence = [&](int milliseconds) { analyzer.pushSamples(std::vector<float>(static_cast<size_t>(milliseconds) * 48 * 2)); };
	const auto level = [&](double frequency) { return levelAt(analyzer, analyzer.computeSpectrumDb(DefaultSmoothing), frequency); };

	CHECK(level(6000.0) > -15.0);
	pushSilence(45); // Longer than the shortest window
	CHECK(level(6000.0) < -100.0);
	CHECK(level(750.0) > -15.0);
	CHECK(level(100.0) > -15.0);
	pushSilence(130);
	CHECK(level(750.0) < -100.0);
	CHECK(level(100.0) > -15.0);
	pushSilence(520);
	CHECK(level(100.0) < -100.0);
}

TEST_CASE("Spectrum: the FFTs fade into each other where one takes over from another", "[spectrum]")
{
	// 45 ms after a tone stopped, the shortest window holds only silence, while the middle one still holds most of the tone
	const auto levelAfterStop = [](double frequency) {
		SpectrumAnalyzer analyzer{ 48000, 2 };
		analyzer.pushSamples(stereoSine(48000, frequency, 1.0, 1.0));
		analyzer.pushSamples(std::vector<float>(45 * 48 * 2));
		return levelAt(analyzer, analyzer.computeSpectrumDb(DefaultSmoothing), frequency);
	};

	const double middleWindowOnly = levelAfterStop(1200.0);
	CHECK(middleWindowOnly > -6.0);
	CHECK(levelAfterStop(1350.0) == Approx(middleWindowOnly - 1.48).margin(0.5)); // 71% of the middle window
	CHECK(levelAfterStop(1500.0) == Approx(middleWindowOnly - 3.01).margin(0.5));
	CHECK(levelAfterStop(1700.0) == Approx(middleWindowOnly - 8.62).margin(0.7)); // 14%
	CHECK(levelAfterStop(1800.0) < -100.0);
}

TEST_CASE("Spectrum: smoothing widens the peak of a tone and keeps its level", "[spectrum]")
{
	const std::vector<float> samples = stereoSine(48000, 1000.0, 1.0, 1.0);
	const std::vector<double> narrow = spectrumOf(samples, 48000, 2, 1.0 / 24.0);
	const std::vector<double> wide = spectrumOf(samples, 48000, 2, 1.0 / 3.0);

	CHECK(std::ranges::max(narrow) == Approx(0.0).margin(0.5));
	CHECK(std::ranges::max(wide) == Approx(0.0).margin(0.05));

	const auto pointsNearPeak = [](const std::vector<double>& spectrum) { return std::ranges::count_if(spectrum, [](double level) { return level > -3.0; }); };
	CHECK(pointsNearPeak(narrow) == Approx(4).margin(3));
	CHECK(pointsNearPeak(wide) == Approx(32).margin(3));
}
