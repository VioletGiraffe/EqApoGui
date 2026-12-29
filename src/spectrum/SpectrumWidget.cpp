#include "SpectrumWidget.h"
#include "SpectrumControls.h"

#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

inline constexpr double MinFreq = SpectrumAnalyzer::MinFrequency;
inline constexpr double MaxFreq = SpectrumAnalyzer::MaxFrequency;
inline constexpr double MinDb = -90.0;
inline constexpr double MaxDb = 0.0;
inline constexpr int UpdateIntervalMs = 33;

SpectrumWidget::SpectrumWidget(QWidget* parent) : QWidget(parent)
{
	setWindowTitle("Audio Spectrum (WIP)");
	resize(900, 400);

	_controls = new SpectrumControls(this);
	_controls->setAutoFillBackground(true);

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
	const HRESULT hr = _source.update(_controls->smoothingOctaves(), _controls->fallSpeed());
	_errorText = FAILED(hr) ? QString("Can't capture audio (error 0x%1), trying again...").arg((uint32_t)hr, 8, 16, QChar('0')) : QString{};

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
	points.reserve(_source.levels().size());
	for (size_t i = 0; i < _source.levels().size(); ++i)
	{
		const double x = (std::log10(_source.frequencies()[i]) - logMin) / (logMax - logMin) * w;
		const double y = (1.0 - (std::clamp(_source.levels()[i], MinDb, MaxDb) - MinDb) / (MaxDb - MinDb)) * h;
		points.emplace_back(x, y);
	}

	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(QColor(80, 200, 120), 1.5));
	p.drawPolyline(points.data(), (int)points.size());
}
