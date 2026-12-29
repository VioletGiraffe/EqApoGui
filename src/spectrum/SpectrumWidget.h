#pragma once

#include "SpectrumAnalyzer.h"
#include "WasapiLoopbackCapture.h"

#include <QWidget>

#include <optional>
#include <vector>

// Temporary top-level window for experimenting with real-time audio spectrum visualization
class SpectrumWidget final : public QWidget {
public:
	explicit SpectrumWidget(QWidget* parent = nullptr);

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	void updateSpectrum();

private:
	WasapiLoopbackCapture _capture;
	std::optional<SpectrumAnalyzer> _analyzer; // Created for the format of the first audio, and again when the format changes
	std::vector<float> _chunk;      // reused capture poll buffer
	std::vector<double> _displayDb; // one value per frequency of the analyzer, decay-smoothed
	QString _errorText;             // non-empty = capture failed, widget shows the message instead
};
