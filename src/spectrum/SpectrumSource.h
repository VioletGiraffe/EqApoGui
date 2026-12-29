#pragma once

#include "SpectrumAnalyzer.h"
#include "WasapiLoopbackCapture.h"

#include <QString>

#include <chrono>
#include <optional>
#include <vector>

// The spectrum of what the default output device plays, for a display that calls update() many times per second.
// Every level rises at once and falls at a constant speed.
// Captures from the first update() until it is destroyed. To pause, destroy it: after a longer time without calls, the next update() analyzes outdated audio.
class SpectrumSource final {
public:
	// Analyzes the audio since the previous call. fallSpeed: in dB per second.
	// On failure the levels stay as they are, and later calls try again.
	void update(double smoothingOctaves, double fallSpeed);

	// Describes the failure of the last update() to the user, empty after a success
	[[nodiscard]] const QString& errorText() const { return _errorText; }

	// One level in dB for each of frequencies(), see SpectrumAnalyzer. Both are empty before the first successful update().
	[[nodiscard]] const std::vector<double>& levels() const { return _levels; }
	[[nodiscard]] const std::vector<double>& frequencies() const { return _frequencies; }

private:
	WasapiLoopbackCapture _capture;
	std::optional<SpectrumAnalyzer> _analyzer; // Created for the format of the first audio, and again when the format changes
	std::vector<float> _samples; // Kept only to reuse the memory

	std::vector<double> _levels;
	std::vector<double> _frequencies;
	std::chrono::steady_clock::time_point _lastUpdateTime;
	QString _errorText;
};
