#pragma once

#include "kiss_fft.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// Spectrum of the most recent audio as a line over a logarithmic frequency axis.
// Low frequencies are analyzed over a longer time than high ones: that separates bass notes and still follows fast treble.
// Every point is the energy within a fraction of an octave around it, so tones and noise have the same level whatever the FFT size.
// Channels are combined by energy, so sound with opposite phase in two channels does not cancel.
class SpectrumAnalyzer final {
public:
	SpectrumAnalyzer(uint32_t sampleRate, uint32_t channelCount);

	// Interleaved samples, a whole number of frames
	void pushSamples(std::span<const float> samples);

	// One level in dB for each of frequencies(). A full-scale sine in both stereo channels reads 0, silence reads MinLevelDb.
	// smoothingOctaves: the width of the frequency range that is added up around each point. Wider in the bass if the FFT needs it.
	const std::vector<double>& computeSpectrumDb(double smoothingOctaves);

	// Ascending, evenly spaced on a logarithmic axis. Ends at half the sample rate if that is below MaxFrequency.
	[[nodiscard]] const std::vector<double>& frequencies() const { return _frequencies; }

	[[nodiscard]] uint32_t sampleRate() const { return _sampleRate; }
	[[nodiscard]] uint32_t channelCount() const { return _channelCount; }

	static constexpr double MinFrequency = 15.0;
	static constexpr double MaxFrequency = 24000.0;
	static constexpr double MinLevelDb = -150.0;

private:
	struct FftDeleter {
		void operator()(kiss_fft_cfg config) const { kiss_fft_free(config); }
	};

	// One FFT size, used for one part of the frequency axis
	struct Band {
		size_t fftSize = 0;
		double maxFrequency = 0.0; // The middle of the crossfade to the next band
		std::unique_ptr<kiss_fft_state, FftDeleter> fft;
		std::vector<float> window; // Scaled so that the energy of a full-scale sine adds up to 1
		std::vector<double> energyBelow; // Element i: the energy in all bins below i
	};

	// How much of the point comes from bands[bandIndex + 1], the rest comes from bands[bandIndex]
	struct BandMix {
		size_t bandIndex = 0;
		double nextBandWeight = 0.0;
	};

	void analyzeBand(Band& band, double maxFrequency);
	[[nodiscard]] double energyBetween(const Band& band, double lowFrequency, double highFrequency) const;

private:
	const uint32_t _sampleRate;
	const uint32_t _channelCount;

	std::vector<Band> _bands; // From the lowest frequencies and the longest FFT to the highest and the shortest
	std::vector<double> _frequencies;
	std::vector<BandMix> _bandMixes; // One per frequency
	std::vector<double> _spectrumDb;

	std::vector<float> _ringBuffer; // Interleaved, as many frames as the longest FFT needs
	size_t _ringWriteFrame = 0; // The oldest frame, overwritten next

	std::vector<kiss_fft_cpx> _fftInput;
	std::vector<kiss_fft_cpx> _fftOutput;
};
