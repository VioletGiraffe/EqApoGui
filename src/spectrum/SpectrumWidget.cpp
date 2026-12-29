#include "SpectrumWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSettings>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

inline constexpr double MinFreq = SpectrumAnalyzer::MinFrequency;
inline constexpr double MaxFreq = SpectrumAnalyzer::MaxFrequency;
inline constexpr double MinDb = -90.0;
inline constexpr double MaxDb = 0.0;
inline constexpr int UpdateIntervalMs = 33;

inline constexpr int DefaultFallSpeed = 40; // dB per second
inline constexpr int DefaultSmoothing = 24;
inline constexpr std::array SmoothingWidths{ 48, 24, 12, 6, 3 }; // 24: 1/24 octave

inline constexpr auto FallSpeedKey = "spectrum/fallSpeed";
inline constexpr auto SmoothingKey = "spectrum/smoothing"; // One of SmoothingWidths

SpectrumWidget::SpectrumWidget(QWidget* parent) : QWidget(parent)
{
	setWindowTitle("Audio Spectrum (WIP)");
	resize(900, 400);

	_controls = new QWidget(this);
	_controls->setAutoFillBackground(true);
	auto* controlsLayout = new QHBoxLayout(_controls);

	// valueText: returns the text shown beside the slider for a value
	const auto addSlider = [&](const QString& title, int min, int max, int value, const auto& valueText) {
		auto* slider = new QSlider(Qt::Horizontal, _controls);
		slider->setRange(min, max);
		slider->setValue(value);

		auto* valueLabel = new QLabel(valueText(slider->value()), _controls);
		valueLabel->setMinimumWidth(valueLabel->fontMetrics().horizontalAdvance("1/24 octave "));
		connect(slider, &QSlider::valueChanged, valueLabel, [valueLabel, valueText](int newValue) { valueLabel->setText(valueText(newValue)); });

		controlsLayout->addWidget(new QLabel(title, _controls));
		controlsLayout->addWidget(slider);
		controlsLayout->addWidget(valueLabel);
		return slider;
	};

	const QSettings settings;
	_fallSpeedSlider = addSlider("Fall speed:", 10, 200, settings.value(FallSpeedKey, DefaultFallSpeed).toInt(),
		[](int value) { return QString("%1 dB/s").arg(value); });
	connect(_fallSpeedSlider, &QSlider::valueChanged, this, [](int value) { QSettings{}.setValue(FallSpeedKey, value); });

	auto smoothing = std::ranges::find(SmoothingWidths, settings.value(SmoothingKey, DefaultSmoothing).toInt());
	if (smoothing == SmoothingWidths.end())
		smoothing = std::ranges::find(SmoothingWidths, DefaultSmoothing);
	_smoothingSlider = addSlider("Smoothing:", 0, static_cast<int>(SmoothingWidths.size()) - 1, static_cast<int>(smoothing - SmoothingWidths.begin()),
		[](int index) { return QString("1/%1 octave").arg(SmoothingWidths[index]); });
	_smoothingSlider->setPageStep(1);
	connect(_smoothingSlider, &QSlider::valueChanged, this, [](int index) { QSettings{}.setValue(SmoothingKey, SmoothingWidths[index]); });

	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(_controls);
	layout->addStretch();

	QTimer* timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, &SpectrumWidget::updateSpectrum);
	timer->start(UpdateIntervalMs);
}

void SpectrumWidget::updateSpectrum()
{
	if (const HRESULT hr = _capture.readNewAudio(_chunk); FAILED(hr))
	{
		_errorText = QString("Can't capture audio (error 0x%1), trying again...").arg((uint32_t)hr, 8, 16, QChar('0'));
		update();
		return;
	}
	_errorText.clear();

	if (!_analyzer || _analyzer->sampleRate() != _capture.sampleRate() || _analyzer->channelCount() != _capture.channelCount())
	{
		_analyzer.emplace(_capture.sampleRate(), _capture.channelCount());
		_displayDb.assign(_analyzer->frequencies().size(), MinDb);
	}

	_analyzer->pushSamples(_chunk);

	const std::vector<double>& spectrumDb = _analyzer->computeSpectrumDb(1.0 / SmoothingWidths[_smoothingSlider->value()]);

	// Instant attack, constant-rate decay
	const auto now = std::chrono::steady_clock::now();
	const double decay = _fallSpeedSlider->value() * std::chrono::duration<double>(now - _lastUpdateTime).count();
	_lastUpdateTime = now;
	for (size_t i = 0; i < _displayDb.size(); ++i)
		_displayDb[i] = std::max(spectrumDb[i], _displayDb[i] - decay);

	update();
}

void SpectrumWidget::paintEvent(QPaintEvent* /*event*/)
{
	QPainter p(this);
	const QRect plotArea = rect().adjusted(0, _controls->height(), 0, 0);
	p.fillRect(plotArea, QColor(20, 20, 30));

	if (!_errorText.isEmpty())
	{
		p.setPen(Qt::white);
		p.drawText(plotArea, Qt::AlignCenter, _errorText);
		return;
	}

	p.translate(plotArea.topLeft());
	const double w = plotArea.width();
	const double h = plotArea.height();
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

	std::vector<QPointF> points;
	points.reserve(_displayDb.size());
	for (size_t i = 0; i < _displayDb.size(); ++i)
	{
		const double x = (std::log10(_analyzer->frequencies()[i]) - logMin) / (logMax - logMin) * w;
		const double y = (1.0 - (std::clamp(_displayDb[i], MinDb, MaxDb) - MinDb) / (MaxDb - MinDb)) * h;
		points.emplace_back(x, y);
	}

	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(QColor(80, 200, 120), 1.5));
	p.drawPolyline(points.data(), (int)points.size());
}
