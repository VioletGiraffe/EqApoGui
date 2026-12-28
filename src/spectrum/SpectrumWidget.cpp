#include "SpectrumWidget.h"

#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>

inline constexpr double MinFreq = 15.0;
inline constexpr double MaxFreq = 20000.0;
inline constexpr double MinDb = -90.0;
inline constexpr double MaxDb = 0.0;
inline constexpr int UpdateIntervalMs = 33;
inline constexpr float DecayDbPerSecond = 40.0f;

SpectrumWidget::SpectrumWidget(QWidget* parent) : QWidget(parent)
{
	setWindowTitle("Audio Spectrum (WIP)");
	resize(900, 400);

	if (FAILED(_capture.Initialize()))
	{
		_errorText = "Failed to initialize WASAPI loopback capture";
		return;
	}

	const int sampleRate = (int)_capture.GetSampleRate();
	_analyzer.SetSampleRate(sampleRate);
	_analyzer.SetFftSize(SpectrumAnalyzer::ChooseFftSize(sampleRate));
	_displayDb.assign(_analyzer.GetBinCount(), (float)MinDb);

	if (FAILED(_capture.Start()))
	{
		_errorText = "Failed to start audio capture";
		return;
	}

	QTimer* timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, &SpectrumWidget::updateSpectrum);
	timer->start(UpdateIntervalMs);
}

void SpectrumWidget::updateSpectrum()
{
	if (SUCCEEDED(_capture.ProcessAudio(_chunk)) && !_chunk.empty())
		_analyzer.PushSamples(_chunk.data(), (int)_chunk.size(), (int)_capture.GetChannelCount());

	const std::vector<float>& spectrumDb = _analyzer.ComputeSpectrumDb();

	// Instant attack, constant-rate decay
	const float decay = DecayDbPerSecond * UpdateIntervalMs * 1e-3f;
	for (size_t i = 0; i < _displayDb.size(); ++i)
		_displayDb[i] = std::max(spectrumDb[i], _displayDb[i] - decay);

	update();
}

void SpectrumWidget::paintEvent(QPaintEvent* /*event*/)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(20, 20, 30));

	if (!_errorText.isEmpty())
	{
		p.setPen(Qt::white);
		p.drawText(rect(), Qt::AlignCenter, _errorText);
		return;
	}

	const double w = width();
	const double h = height();
	const double logMin = std::log10(MinFreq);
	const double logMax = std::log10(MaxFreq);

	// Grid: frequency decades and 10 dB steps
	p.setPen(QColor(55, 55, 70));
	static constexpr std::array gridFreqs{ 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
	for (const int freq : gridFreqs)
	{
		const double x = (std::log10((double)freq) - logMin) / (logMax - logMin) * w;
		p.drawLine(QPointF(x, 0.0), QPointF(x, h));
	}
	for (double db = MaxDb - 10.0; db > MinDb; db -= 10.0)
	{
		const double y = (1.0 - (db - MinDb) / (MaxDb - MinDb)) * h;
		p.drawLine(QPointF(0.0, y), QPointF(w, y));
	}

	p.setPen(QColor(140, 140, 160));
	for (const int freq : gridFreqs)
	{
		const double x = (std::log10((double)freq) - logMin) / (logMax - logMin) * w;
		const QString label = freq >= 1000 ? QString("%1k").arg(freq / 1000) : QString::number(freq);
		p.drawText(QPointF(x + 3.0, h - 4.0), label);
	}

	// Spectrum polyline, aggregated to the max (highest dB) per pixel column
	std::vector<QPointF> points;
	points.reserve((size_t)w + 1);
	int prevX = -1;

	for (int bin = 1, count = _analyzer.GetBinCount(); bin < count; ++bin) // bin 0 is DC
	{
		const double freq = _analyzer.GetFrequency(bin);
		if (freq < MinFreq)
			continue;
		if (freq > MaxFreq)
			break;

		const double x = (std::log10(freq) - logMin) / (logMax - logMin) * w;
		const double db = std::clamp((double)_displayDb[bin], MinDb, MaxDb);
		const double y = (1.0 - (db - MinDb) / (MaxDb - MinDb)) * h;

		if (const int xi = (int)x; xi == prevX)
			points.back().setY(std::min(points.back().y(), y)); // highest dB = smallest y
		else
		{
			points.emplace_back(x, y);
			prevX = xi;
		}
	}

	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(QColor(80, 200, 120), 1.5));
	p.drawPolyline(points.data(), (int)points.size());
}
