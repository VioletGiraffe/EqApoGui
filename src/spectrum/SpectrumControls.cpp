#include "SpectrumControls.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSlider>
#include <QString>

#include <algorithm>
#include <array>

inline constexpr int DefaultFallSpeed = 40; // dB per second
inline constexpr int DefaultSmoothing = 24;
inline constexpr std::array SmoothingWidths{ 48, 24, 12, 6, 3 }; // 24: 1/24 octave

inline constexpr auto FallSpeedKey = "spectrum/fallSpeed";
inline constexpr auto SmoothingKey = "spectrum/smoothing"; // One of SmoothingWidths

SpectrumControls::SpectrumControls(QWidget* parent) : QWidget(parent)
{
	auto* layout = new QHBoxLayout(this);

	// valueText: returns the text shown beside the slider for a value
	const auto addSlider = [&](const QString& title, int min, int max, int value, const auto& valueText) {
		auto* slider = new QSlider(Qt::Horizontal, this);
		slider->setRange(min, max);
		slider->setValue(value);
		slider->setMinimumWidth(50);

		auto* valueLabel = new QLabel(valueText(slider->value()), this);
		valueLabel->setMinimumWidth(valueLabel->fontMetrics().horizontalAdvance("1/24 octave "));
		connect(slider, &QSlider::valueChanged, valueLabel, [valueLabel, valueText](int newValue) { valueLabel->setText(valueText(newValue)); });

		layout->addWidget(new QLabel(title, this));
		layout->addWidget(slider);
		layout->addWidget(valueLabel);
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
}

double SpectrumControls::fallSpeed() const
{
	return _fallSpeedSlider->value();
}

double SpectrumControls::smoothingOctaves() const
{
	return 1.0 / SmoothingWidths[_smoothingSlider->value()];
}
