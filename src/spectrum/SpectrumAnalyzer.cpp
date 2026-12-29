#include "SpectrumAnalyzer.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

struct BandParameters {
	size_t fftSizeAt48kHz;
	double maxFrequency;
};
inline constexpr BandParameters Bands[] = { { 32768, 375.0 }, { 8192, 1500.0 }, { 2048, SpectrumAnalyzer::MaxFrequency } };

inline constexpr int PointsPerOctave = 96;
// The windows cover different stretches of time. Without a crossfade, changing sound makes a false spike where they meet.
inline constexpr double CrossfadeOctaves = 0.5;
// The least width of the range that is added up around a point, in bins of the longest FFT.
// The FFT spreads a tone over a few bins, so a narrower range misses part of its energy. 2.5 bins keep the level within 0.6 dB.
inline constexpr double MinWidthInBins = 2.5;

// The power of two that keeps the duration of the FFT windows closest to that at 48 kHz
static double fftSizeScale(uint32_t sampleRate)
{
	return std::exp2(std::round(std::log2(sampleRate / 48000.0)));
}

// Blackman window. The energy of a full-scale sine, added up over the bins of its peak, is 1.
static std::vector<float> createWindow(size_t size)
{
	std::vector<double> window(size);
	double sumOfSquares = 0.0;
	for (size_t i = 0; i < size; ++i)
	{
		const double phase = 2.0 * std::numbers::pi * i / size;
		window[i] = 0.42 - 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
		sumOfSquares += window[i] * window[i];
	}

	const double scale = 2.0 / std::sqrt(size * sumOfSquares);
	std::vector<float> scaledWindow(size);
	std::ranges::transform(window, scaledWindow.begin(), [scale](double value) { return static_cast<float>(value * scale); });
	return scaledWindow;
}

SpectrumAnalyzer::SpectrumAnalyzer(uint32_t sampleRate, uint32_t channelCount) : _sampleRate{ sampleRate }, _channelCount{ channelCount }
{
	assert(sampleRate > 0 && channelCount > 0);

	for (const BandParameters& parameters : Bands)
	{
		Band& band = _bands.emplace_back();
		band.fftSize = static_cast<size_t>(parameters.fftSizeAt48kHz * fftSizeScale(sampleRate));
		band.maxFrequency = parameters.maxFrequency;
		band.fft.reset(kiss_fft_alloc(static_cast<int>(band.fftSize), 0, nullptr, nullptr));
		band.window = createWindow(band.fftSize);
		band.energyBelow.resize(band.fftSize / 2 + 1);
	}

	const size_t maxFftSize = _bands.front().fftSize;
	_ringBuffer.resize(maxFftSize * channelCount);
	_fftInput.resize(maxFftSize);
	_fftOutput.resize(maxFftSize);

	const double maxFrequency = std::min(MaxFrequency, sampleRate / 2.0);
	for (int i = 0; ; ++i)
	{
		const double frequency = MinFrequency * std::exp2(static_cast<double>(i) / PointsPerOctave);
		if (frequency > maxFrequency)
			break;

		BandMix mix;
		while (mix.bandIndex + 1 < _bands.size() && frequency >= _bands[mix.bandIndex].maxFrequency * std::exp2(CrossfadeOctaves / 2.0))
			++mix.bandIndex;
		if (mix.bandIndex + 1 < _bands.size())
			mix.nextBandWeight = std::max(0.5 + std::log2(frequency / _bands[mix.bandIndex].maxFrequency) / CrossfadeOctaves, 0.0);

		_frequencies.push_back(frequency);
		_bandMixes.push_back(mix);
	}
	_spectrumDb.assign(_frequencies.size(), MinLevelDb);
}

void SpectrumAnalyzer::pushSamples(std::span<const float> samples)
{
	assert(samples.size() % _channelCount == 0);

	const size_t ringFrames = _ringBuffer.size() / _channelCount;
	samples = samples.last(std::min(samples.size(), _ringBuffer.size())); // Anything older would be overwritten at once

	const size_t untilEnd = std::min(samples.size(), _ringBuffer.size() - _ringWriteFrame * _channelCount);
	std::ranges::copy(samples.first(untilEnd), _ringBuffer.begin() + _ringWriteFrame * _channelCount);
	std::ranges::copy(samples.subspan(untilEnd), _ringBuffer.begin());
	_ringWriteFrame = (_ringWriteFrame + samples.size() / _channelCount) % ringFrames;
}

const std::vector<double>& SpectrumAnalyzer::computeSpectrumDb(double smoothingOctaves)
{
	assert(smoothingOctaves > 0.0);

	const double halfWidthRatio = std::exp2(smoothingOctaves / 2.0);
	const double minHalfWidthHz = MinWidthInBins / 2.0 * _sampleRate / _bands.front().fftSize;
	const auto upperEdge = [&](double frequency) { return std::max(frequency * halfWidthRatio, frequency + minHalfWidthHz); };
	const auto lowerEdge = [&](double frequency) { return std::min(frequency / halfWidthRatio, frequency - minHalfWidthHz); };

	for (Band& band : _bands)
		analyzeBand(band, upperEdge(band.maxFrequency * std::exp2(CrossfadeOctaves / 2.0)));

	const double minEnergy = std::pow(10.0, MinLevelDb / 10.0);
	for (size_t i = 0; i < _frequencies.size(); ++i)
	{
		const double low = lowerEdge(_frequencies[i]);
		const double high = upperEdge(_frequencies[i]);
		const BandMix& mix = _bandMixes[i];

		double energy = energyBetween(_bands[mix.bandIndex], low, high);
		if (mix.nextBandWeight > 0.0)
			energy = std::lerp(energy, energyBetween(_bands[mix.bandIndex + 1], low, high), mix.nextBandWeight);

		_spectrumDb[i] = 10.0 * std::log10(std::max(energy, minEnergy));
	}

	return _spectrumDb;
}

// Fills energyBelow for frequencies up to maxFrequency
void SpectrumAnalyzer::analyzeBand(Band& band, double maxFrequency)
{
	const size_t size = band.fftSize;
	const size_t ringFrames = _ringBuffer.size() / _channelCount;
	const size_t firstFrame = (_ringWriteFrame + ringFrames - size) % ringFrames;
	// One bin more than maxFrequency needs, for the interpolation in energyBetween()
	const size_t binCount = std::min(size / 2, static_cast<size_t>(maxFrequency * size / _sampleRate) + 2);

	std::ranges::fill(band.energyBelow, 0.0);

	// One complex FFT analyzes two channels, one as the real and one as the imaginary part.
	// Their combined energy at bin i is the average of the energy at the bins i and size - i.
	for (uint32_t channel = 0; channel < _channelCount; channel += 2)
	{
		const bool hasSecondChannel = channel + 1 < _channelCount;
		for (size_t i = 0, ringFrame = firstFrame; i < size; ++i)
		{
			const float* frame = &_ringBuffer[ringFrame * _channelCount];
			_fftInput[i] = { frame[channel] * band.window[i], hasSecondChannel ? frame[channel + 1] * band.window[i] : 0.0f };
			if (++ringFrame == ringFrames)
				ringFrame = 0;
		}

		kiss_fft(band.fft.get(), _fftInput.data(), _fftOutput.data());

		for (size_t i = 1; i < binCount; ++i) // Bin 0 is the constant offset of the signal
		{
			const kiss_fft_cpx a = _fftOutput[i];
			const kiss_fft_cpx b = _fftOutput[size - i];
			band.energyBelow[i + 1] += (double{ a.r } * a.r + double{ a.i } * a.i + double{ b.r } * b.r + double{ b.i } * b.i) / 2.0;
		}
	}

	// With two or more channels, a sine has full level when it plays in two of them
	const double channelScale = _channelCount > 1 ? 0.5 : 1.0;
	double sum = 0.0;
	for (double& energy : band.energyBelow)
	{
		sum += energy * channelScale;
		energy = sum;
	}
}

double SpectrumAnalyzer::energyBetween(const Band& band, double lowFrequency, double highFrequency) const
{
	// Bin i covers the frequencies of the positions i - 0.5 to i + 0.5. Its energy counts as spread evenly over them.
	const auto energyBelowFrequency = [&](double frequency) {
		const double position = std::min(frequency * band.fftSize / _sampleRate + 0.5, static_cast<double>(band.energyBelow.size() - 1));
		const size_t bin = std::min(static_cast<size_t>(position), band.energyBelow.size() - 2);
		return std::lerp(band.energyBelow[bin], band.energyBelow[bin + 1], position - bin);
	};
	return energyBelowFrequency(highFrequency) - energyBelowFrequency(lowFrequency);
}
