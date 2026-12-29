#pragma once

#include "SpectrumSource.h"

#include <QString>
#include <QWidget>

class SpectrumControls;

// Temporary top-level window for experimenting with real-time audio spectrum visualization
class SpectrumWidget final : public QWidget {
public:
	explicit SpectrumWidget(QWidget* parent = nullptr);

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	void updateSpectrum();

private:
	SpectrumControls* _controls = nullptr; // At the top, the spectrum is drawn below it
	SpectrumSource _source;
	QString _errorText; // Shown instead of the spectrum if it is not empty
};
