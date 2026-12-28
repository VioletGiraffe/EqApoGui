#pragma once

#include "kiss_fftr.h"

#include <vector>

// Streaming spectrum analyzer: samples are pushed continuously into a ring buffer,
// the spectrum is recomputed on demand from the most recent fftSize samples.
class SpectrumAnalyzer {
public:
	SpectrumAnalyzer(int fftSize = 16384, int sampleRate = 48000);
	~SpectrumAnalyzer();

	SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
	SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;

	// Stream interleaved samples in; mixed to mono internally
	void PushSamples(const float* samples, int numSamples, int channels);

	// Recompute from the most recent fftSize samples.
	// Returns amplitude spectrum in dBFS (a full-scale sine reads ~0), array of size (fftSize/2 + 1)
	const std::vector<float>& ComputeSpectrumDb();

	[[nodiscard]] const std::vector<float>& GetSpectrumDb() const { return m_spectrumDb; }

	// Center frequency of a given bin
	[[nodiscard]] float GetFrequency(int bin) const;
	[[nodiscard]] int GetBinCount() const;

	void SetFftSize(int fftSize);
	[[nodiscard]] int GetFftSize() const;
	void SetSampleRate(int sampleRate);
	[[nodiscard]] int GetSampleRate() const;

	// Smallest power of two giving <= ~3 Hz per bin, so higher sample rates use larger FFTs
	// (16384 at 44.1/48 kHz = ~340 ms window, 32768 at 88.2/96 kHz)
	[[nodiscard]] static int ChooseFftSize(int sampleRate);

	enum WindowType {
		WINDOW_NONE,
		WINDOW_HANN,
		WINDOW_HAMMING,
		WINDOW_BLACKMAN
	};
	void SetWindowType(WindowType type);

private:
	void InitializeFFT();
	void CleanupFFT();
	void GenerateWindow();

private:
	int m_fftSize = 0;
	int m_sampleRate = 0;
	WindowType m_windowType = WINDOW_BLACKMAN;

	kiss_fftr_cfg m_fftConfig = nullptr;
	std::vector<float> m_ringBuffer;  // the most recent m_fftSize mono samples; m_ringWriteIndex points at the oldest
	size_t m_ringWriteIndex = 0;
	std::vector<float> m_window;
	float m_windowSum = 0.0f;
	std::vector<float> m_fftInput;
	std::vector<kiss_fft_cpx> m_fftOutput;
	std::vector<float> m_spectrumDb;
};
