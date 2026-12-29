#pragma once

#include "Filter.h"

#include <QString>
#include <QWidget>

#include <chrono>
#include <optional>
#include <vector>

class FrequencyResponseWidget final : public QWidget {
public:
	explicit FrequencyResponseWidget(QWidget* parent = nullptr);

	void setFilters(const std::vector<FilterUniquePtr>& filters);
	void setSampleRate(double sampleRate);

	// Drawn behind the curve until the next call. levels: in dB, one for each of the ascending frequencies. Both empty: no spectrum.
	void setSpectrum(const std::vector<double>& frequencies, const std::vector<double>& levels);
	void setSpectrumMessage(const QString& message); // Shown in a corner of the plot
	// Matched: the spectrum has as many dB per pixel as the curve, and its recent peak is near the top.
	// Otherwise it has a scale of its own.
	void setSpectrumScaleMatched(bool matched);

	void updateResponse();

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	void drawSpectrum(QPainter& painter);
	void drawGrid(QPainter& painter);
	void drawResponse(QPainter& painter);
	double freqToX(double freq) const;

private:
	std::vector<double> _frequencies;
	std::vector<double> _response;
	const std::vector<FilterUniquePtr>* _filters = nullptr;

	double _minDb = -12.0;
	double _maxDb = 12.0;
	double _sampleRate = 48000.0; // fallback when the device rate cannot be queried

	std::vector<double> _spectrumFrequencies;
	std::vector<double> _spectrumLevels;
	QString _spectrumMessage;
	bool _spectrumScaleMatched = false;
	std::optional<double> _spectrumPeak; // Recent peak level, follows the actual one gradually. Empty before the first sound.
	std::chrono::steady_clock::time_point _lastSpectrumTime;
};
