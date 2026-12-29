#include "FrequencyResponseWidget.h"

#include <QColor>
#include <QPainter>
#include <QPen>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iterator>

inline constexpr int MarginLeft = 40;
inline constexpr int MarginRight = 5;
inline constexpr int MarginTop = 5;
inline constexpr int MarginBottom = 25;

inline constexpr double MinRangeDb = 6.0; // The smallest height of the dB axis

// The look of the spectrum
inline constexpr QColor SpectrumLineColor{ 90, 180, 120 };
inline constexpr QColor SpectrumFillColor{ 90, 180, 120, 60 };
inline constexpr double SpectrumLineWidth = 1.0;
// Its own scale
inline constexpr double SpectrumMinDb = -90.0;
inline constexpr double SpectrumMaxDb = 0.0;
// Matched to the scale of the curve
inline constexpr double SpectrumPeakMarginDb = 2.0; // From the recent peak to the top
// The time in which the recent peak covers 63% of the way to the actual one.
// Rising is faster: until the recent peak has caught up with louder sound, the top of the spectrum is cut off.
inline constexpr double SpectrumPeakRiseSeconds = 0.5;
inline constexpr double SpectrumPeakFallSeconds = 3.0;
inline constexpr double SpectrumQuietDb = -70.0; // The recent peak doesn't follow quieter sound, otherwise silence would be magnified

// Generate logarithmically-spaced frequencies from 20 Hz to 20 kHz
inline void generateLogFrequencies(std::vector<double>& frequencies, size_t numPoints)
{
	frequencies.resize(numPoints);

	const double minFreq = 15.0;
	const double maxFreq = 20000.0;
	const double logMin = std::log10(minFreq);
	const double logMax = std::log10(maxFreq);

	for (size_t i = 0; i < numPoints; ++i)
	{
		double logFreq = logMin + (logMax - logMin) * i / (numPoints - 1);
		frequencies[i] = std::pow(10.0, logFreq);
	}
}

inline double dbToY(double db, double minDb, double maxDb)
{
	// Linear scale, inverted (0 dB at center, positive up, negative down)
	return 1.0 - (db - minDb) / (maxDb - minDb);
}

FrequencyResponseWidget::FrequencyResponseWidget(QWidget* parent) :
	QWidget(parent)
{
	setMinimumHeight(200);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);

	_response.resize(_frequencies.size(), 0.0);
}

void FrequencyResponseWidget::setFilters(const std::vector<FilterUniquePtr>& filters)
{
	_filters = &filters;

	_response.clear();
	_frequencies.clear(); // Will be regenerated in paintEvent

	update();
}

void FrequencyResponseWidget::setSampleRate(double sampleRate)
{
	if (sampleRate == _sampleRate)
		return;

	_sampleRate = sampleRate;
	if (_frequencies.size() > 1) // before the first paint there is no response to recalculate yet
		updateResponse();
}

void FrequencyResponseWidget::setSpectrum(const std::vector<double>& frequencies, const std::vector<double>& levels)
{
	assert(frequencies.size() == levels.size());

	_spectrumFrequencies = frequencies;
	_spectrumLevels = levels;

	const auto now = std::chrono::steady_clock::now();
	if (const double peak = levels.empty() ? SpectrumMinDb : std::ranges::max(levels); peak > SpectrumQuietDb)
	{
		const double elapsedSeconds = std::chrono::duration<double>(now - _lastSpectrumTime).count();
		const double recentPeak = _spectrumPeak.value_or(peak);
		const double followSeconds = peak > recentPeak ? SpectrumPeakRiseSeconds : SpectrumPeakFallSeconds;
		_spectrumPeak = std::lerp(recentPeak, peak, 1.0 - std::exp(-elapsedSeconds / followSeconds));
	}
	_lastSpectrumTime = now;

	update();
}

void FrequencyResponseWidget::setSpectrumMessage(const QString& message)
{
	if (message == _spectrumMessage)
		return;

	_spectrumMessage = message;
	update();
}

void FrequencyResponseWidget::setSpectrumScaleMatched(bool matched)
{
	_spectrumScaleMatched = matched;
	update();
}

void FrequencyResponseWidget::updateResponse()
{
	assert(_frequencies.size() > 1);

	if (!_filters)
	{
		std::fill(_response.begin(), _response.end(), 0.0);
		_minDb = -12.0;
		_maxDb = 12.0;
		update();
		return;
	}

	_response = calculateFrequencyResponse(*_filters, _frequencies, _sampleRate);

	// Calculate dynamic min and max dB values. Non-finite values are excluded: filters can legitimately
	// produce -inf (a notch null) or NaN (degenerate parameters NaN the coefficients - in E-APO too),
	// and a single one would otherwise turn the whole scale, and thus every drawn point, into NaN.
	double lowest = 0.0, highest = 0.0;
	bool anyFinite = false;
	for (const double db : _response)
	{
		if (!std::isfinite(db))
			continue;
		lowest = anyFinite ? std::min(lowest, db) : db;
		highest = anyFinite ? std::max(highest, db) : db;
		anyFinite = true;
	}
	_minDb = anyFinite ? std::floor(lowest) : -12.0;
	_maxDb = anyFinite ? std::ceil(highest) : 12.0;

	// The range is a divisor in dbToY(), and a flat response would make it zero
	if (const double missingDb = MinRangeDb - (_maxDb - _minDb); missingDb > 0.0)
	{
		_minDb -= std::floor(missingDb / 2.0);
		_maxDb = _minDb + MinRangeDb;
	}

	update();
}

void FrequencyResponseWidget::paintEvent(QPaintEvent* /*event*/)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	// Fill background
	painter.fillRect(rect(), Qt::white);

	const auto canvasWidth = width() - MarginLeft - MarginRight;

	if (canvasWidth != _frequencies.size())
	{
		generateLogFrequencies(_frequencies, canvasWidth);
		updateResponse();
	}

	drawSpectrum(painter);
	drawGrid(painter);
	drawResponse(painter);
}

void FrequencyResponseWidget::drawSpectrum(QPainter& p)
{
	const QRectF plotArea = QRectF{ rect() }.adjusted(MarginLeft, MarginTop, -MarginRight, -MarginBottom);

	if (!_spectrumMessage.isEmpty())
	{
		p.setPen(Qt::gray);
		p.drawText(plotArea.adjusted(5, 3, -5, -3), Qt::AlignTop | Qt::AlignRight, _spectrumMessage);
	}

	if (_spectrumLevels.empty())
		return;

	double minDb = SpectrumMinDb;
	double maxDb = SpectrumMaxDb;
	if (_spectrumScaleMatched)
	{
		maxDb = _spectrumPeak.value_or(SpectrumMaxDb) + SpectrumPeakMarginDb;
		minDb = maxDb - (_maxDb - _minDb);
	}

	QPolygonF line;
	line.reserve(std::ssize(_spectrumLevels) + 2);
	for (size_t i = 0; i < _spectrumLevels.size(); ++i)
	{
		const double level = std::clamp(_spectrumLevels[i], minDb, maxDb);
		line.emplace_back(plotArea.left() + freqToX(_spectrumFrequencies[i]) * plotArea.width(), plotArea.top() + dbToY(level, minDb, maxDb) * plotArea.height());
	}

	p.setPen(QPen(SpectrumLineColor, SpectrumLineWidth));
	p.drawPolyline(line);

	line.emplace_back(line.back().x(), plotArea.bottom());
	line.emplace_back(line.front().x(), plotArea.bottom());
	p.setPen(Qt::NoPen);
	p.setBrush(SpectrumFillColor);
	p.drawPolygon(line);
	p.setBrush(Qt::NoBrush);
}

void FrequencyResponseWidget::drawGrid(QPainter& painter)
{
	const int graphWidth = width() - MarginLeft - MarginRight;
	const int graphHeight = height() - MarginTop - MarginBottom;

	// Draw border
	painter.setPen(QPen(Qt::black, 2));
	painter.drawRect(MarginLeft, MarginTop, graphWidth, graphHeight);

	// Draw horizontal grid lines (dB)
	painter.setPen(QPen(Qt::lightGray, 1));
	QFont font = painter.font();
	font.setPointSize(9);
	painter.setFont(font);
	QFontMetrics fm(font);
	const int labelHeight = fm.height();

	for (double db = _minDb; db <= _maxDb; db += 3.0)
	{
		const int y = MarginTop + static_cast<int>(dbToY(db, _minDb, _maxDb) * graphHeight);

		if (std::abs(db) < 0.1)  // Zero line
			painter.setPen(QPen(Qt::gray, 1, Qt::DashLine));
		else
			painter.setPen(QPen(Qt::lightGray, 1));

		painter.drawLine(MarginLeft, y, MarginLeft + graphWidth, y);

		// Draw label
		painter.setPen(Qt::black);
		QString label = QString("%1 dB").arg(db, 0, 'f', 0);

		if (db == _maxDb)
			painter.drawText(5, labelHeight + 1, label);
		else if (db == _minDb)
			painter.drawText(5, height() - MarginBottom - 1, label);
		else
			painter.drawText(5, y + 5, label);
	}

	// Draw vertical grid lines (frequency)
	const std::array freqMarkers{
		(int)_frequencies.front(),
		20, 30, 40, 60, 80,
		100, 200, 300, 400, 600, 800,
		1000, 2000, 3000, 4000, 5000, 7000,
		10000, 14000,
		(int)_frequencies.back()
	};

	for (size_t i = 0; i < freqMarkers.size(); ++i)
	{
		const int freq = freqMarkers[i];
		int x = MarginLeft + static_cast<int>(freqToX(freq) * graphWidth);
		painter.setPen(QPen(Qt::lightGray, 1));
		painter.drawLine(x, MarginTop, x, MarginTop + graphHeight);

		// Draw label
		painter.setPen(Qt::black);
		QString label;
		if (freq >= 1000 && (freq % 1000 == 0))
			label = QString("%1k").arg(freq / 1000);
		else if (freq >= 1000 && (freq % 1000 != 0))
			label = QString("%1k").arg((float)freq / 1000.0f, 0, 'f', 1);
		else
			label = QString::number(static_cast<int>(freq));

		if (i == freqMarkers.size() - 1) // The last marker is offset to the left so it's not cut off by the right edge
			painter.drawText(x - fm.horizontalAdvance(label), MarginTop + graphHeight + labelHeight, label);
		else
			painter.drawText(x - fm.horizontalAdvance(label) / 2, MarginTop + graphHeight + labelHeight, label);
	}
}

void FrequencyResponseWidget::drawResponse(QPainter& p)
{
	if (_response.empty())
		return;

	const double graphWidth = static_cast<double>(width() - MarginLeft - MarginRight);
	const double graphHeight = static_cast<double>(height() - MarginTop - MarginBottom);

	// Draw the frequency response curve
	p.setPen(QPen(QColor(0, 120, 215), 2));  // Blue curve

	std::vector<QPointF> points;
	points.reserve(_frequencies.size());

	for (size_t i = 0, n = _frequencies.size(); i < n; ++i)
	{
		const double freq = _frequencies[i];
		double db = _response[i];

		if (!std::isfinite(db))
			db = _minDb; // notch nulls (-inf) and NaN points draw at the bottom edge

		// Clamp to visible range
		db = std::max(_minDb, std::min(_maxDb, db));

		const double x = (double)MarginLeft + freqToX(freq) * graphWidth;
		const double y = (double)MarginTop + dbToY(db, _minDb, _maxDb) * graphHeight;

		points.emplace_back(x, y);
	}

	p.drawPolyline(points.data(), (int)points.size());
}

double FrequencyResponseWidget::freqToX(double freq) const
{
	// Logarithmic scale
	double logMin = std::log10(_frequencies.front());
	double logMax = std::log10(_frequencies.back());
	double logFreq = std::log10(freq);
	return (logFreq - logMin) / (logMax - logMin);
}
