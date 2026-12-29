#pragma once

#include <QWidget>

class QSlider;

// Sliders for the settings of the spectrum. Loads the saved values and saves every change.
class SpectrumControls final : public QWidget {
public:
	explicit SpectrumControls(QWidget* parent = nullptr);

	[[nodiscard]] double fallSpeed() const; // dB per second
	[[nodiscard]] double smoothingOctaves() const;

private:
	QSlider* _fallSpeedSlider = nullptr; // dB per second
	QSlider* _smoothingSlider = nullptr; // Index of the width
};
