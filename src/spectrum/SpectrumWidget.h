#pragma once

#include "SpectrumAnalyzer.h"
#include "WasapiLoopbackCapture.h"

#include <QWidget>

#include <chrono>
#include <optional>
#include <vector>

class QSlider;

// Temporary top-level window for experimenting with real-time audio spectrum visualization
class SpectrumWidget final : public QWidget {
public:
	explicit SpectrumWidget(QWidget* parent = nullptr);

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	void updateSpectrum();

private:
	QWidget* _controls = nullptr; // At the top, the spectrum is drawn below it
	QSlider* _fallSpeedSlider = nullptr; // dB per second
	QSlider* _smoothingSlider = nullptr; // Index of the width

	WasapiLoopbackCapture _capture;
	std::optional<SpectrumAnalyzer> _analyzer; // Created for the format of the first audio, and again when the format changes
	std::vector<float> _chunk;      // reused capture poll buffer
	std::vector<double> _displayDb; // one value per frequency of the analyzer, decay-smoothed
	std::chrono::steady_clock::time_point _lastUpdateTime = std::chrono::steady_clock::now();
	QString _errorText;             // non-empty = capture failed, widget shows the message instead
};
