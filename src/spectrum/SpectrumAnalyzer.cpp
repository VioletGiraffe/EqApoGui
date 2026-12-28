#include "SpectrumAnalyzer.h"

#include <cmath>
#include <numbers>

static constexpr float Pi = std::numbers::pi_v<float>;
static constexpr float MinDb = -240.0f; // silence floor, matches the log10 epsilon below

SpectrumAnalyzer::SpectrumAnalyzer(int fftSize, int sampleRate)
	: m_fftSize(fftSize)
	, m_sampleRate(sampleRate)
{
	InitializeFFT();
}

SpectrumAnalyzer::~SpectrumAnalyzer() {
	CleanupFFT();
}

void SpectrumAnalyzer::InitializeFFT() {
	CleanupFFT();

	m_fftConfig = kiss_fftr_alloc(m_fftSize, 0, nullptr, nullptr);

	m_ringBuffer.assign(m_fftSize, 0.0f);
	m_ringWriteIndex = 0;
	m_window.resize(m_fftSize);
	m_fftInput.resize(m_fftSize);
	m_fftOutput.resize(m_fftSize / 2 + 1);
	m_spectrumDb.assign(m_fftSize / 2 + 1, MinDb);

	GenerateWindow();
}

void SpectrumAnalyzer::CleanupFFT() {
	if (m_fftConfig) {
		kiss_fftr_free(m_fftConfig);
		m_fftConfig = nullptr;
	}
}

void SpectrumAnalyzer::PushSamples(const float* samples, int numSamples, int channels) {
	if (channels <= 0)
		return;

	const int frames = numSamples / channels;
	for (int i = 0; i < frames; ++i) {
		float sum = 0.0f;
		for (int c = 0; c < channels; ++c)
			sum += samples[i * channels + c];

		m_ringBuffer[m_ringWriteIndex] = sum / channels;
		m_ringWriteIndex = (m_ringWriteIndex + 1) % m_ringBuffer.size();
	}
}

const std::vector<float>& SpectrumAnalyzer::ComputeSpectrumDb() {
	// Unroll the ring into time order and apply the window
	const size_t n = m_ringBuffer.size();
	for (size_t i = 0; i < n; ++i)
		m_fftInput[i] = m_ringBuffer[(m_ringWriteIndex + i) % n] * m_window[i];

	kiss_fftr(m_fftConfig, m_fftInput.data(), m_fftOutput.data());

	// Amplitude normalized by the window's coherent gain: 2 * |X| / sum(window),
	// so a full-scale sine reads ~0 dBFS. DC and Nyquist bins have no mirror, hence no factor 2.
	const int numBins = m_fftSize / 2 + 1;
	const float scale = 2.0f / m_windowSum;

	for (int i = 0; i < numBins; ++i) {
		const float re = m_fftOutput[i].r;
		const float im = m_fftOutput[i].i;

		float amplitude = std::sqrt(re * re + im * im) * scale;
		if (i == 0 || i == numBins - 1)
			amplitude *= 0.5f;

		m_spectrumDb[i] = 20.0f * std::log10(amplitude + 1e-12f);
	}

	return m_spectrumDb;
}

float SpectrumAnalyzer::GetFrequency(int bin) const {
	return (float)bin * m_sampleRate / m_fftSize;
}

int SpectrumAnalyzer::GetBinCount() const {
	return m_fftSize / 2 + 1;
}

void SpectrumAnalyzer::SetFftSize(int fftSize) {
	if (fftSize != m_fftSize) {
		m_fftSize = fftSize;
		InitializeFFT();
	}
}

int SpectrumAnalyzer::GetFftSize() const {
	return m_fftSize;
}

void SpectrumAnalyzer::SetSampleRate(int sampleRate) {
	m_sampleRate = sampleRate;
}

int SpectrumAnalyzer::GetSampleRate() const {
	return m_sampleRate;
}

int SpectrumAnalyzer::ChooseFftSize(int sampleRate) {
	int size = 1024;
	while (sampleRate / (double)size > 3.0 && size < 65536)
		size *= 2;
	return size;
}

void SpectrumAnalyzer::SetWindowType(WindowType type) {
	if (type != m_windowType) {
		m_windowType = type;
		GenerateWindow();
	}
}

void SpectrumAnalyzer::GenerateWindow() {
	m_windowSum = 0.0f;

	for (int i = 0; i < m_fftSize; i++) {
		float value = 1.0f;
		const float n = (float)i / (m_fftSize - 1);

		switch (m_windowType) {
		case WINDOW_HANN:
			value = 0.5f * (1.0f - cosf(2.0f * Pi * n));
			break;

		case WINDOW_HAMMING:
			value = 0.54f - 0.46f * cosf(2.0f * Pi * n);
			break;

		case WINDOW_BLACKMAN:
			value = 0.42f - 0.5f * cosf(2.0f * Pi * n) + 0.08f * cosf(4.0f * Pi * n);
			break;

		case WINDOW_NONE:
		default:
			value = 1.0f;
			break;
		}

		m_window[i] = value;
		m_windowSum += value;
	}
}
