#pragma once

#include "SpectrumAnalyzer.h"
#include "WasapiLoopbackCapture.h"

#include <QWidget>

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
	SpectrumAnalyzer _analyzer;
	std::vector<float> _chunk;      // reused capture poll buffer
	std::vector<float> _displayDb;  // per-bin display values, decay-smoothed
	QString _errorText;             // non-empty = capture failed, widget shows the message instead
};
