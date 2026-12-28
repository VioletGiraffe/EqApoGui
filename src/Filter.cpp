#include "Filter.h"

#include <cmath>
#include <numbers>

// Shortest representation that survives a save/reload cycle unchanged (no clamping to fixed decimals, no trailing zeros)
static QString formatValue(double value)
{
	return QString::number(value, 'g', 10);
}

// E-APO reads a frequency with exactly three decimals as one with a thousands separator: 100.125 is 100125 Hz, 100.1250 is not
static QString formatFrequencyForConfig(double fc)
{
	QString text = formatValue(fc);
	if (text.size() >= 5 && text[text.size() - 4] == '.')
		text += '0';
	return text;
}

QString PreampFilter::toConfigLine() const
{
	return QString("Preamp: %1 dB").arg(formatValue(_gain));
}

QString PreampFilter::displayName() const
{
	return QString("Preamp: %1 dB").arg(_gain, 0, 'f', 1);
}

QString BiquadFilter::typeToken() const
{
	switch (_type)
	{
	case BiquadType::Peaking:   return "PK";
	case BiquadType::LowPass:   return "LP";
	case BiquadType::HighPass:  return "HP";
	case BiquadType::BandPass:  return "BP";
	case BiquadType::Notch:     return "NO";
	case BiquadType::AllPass:   return "AP";
	case BiquadType::LowShelf:  return _shelfUsesCenterFreq ? "LSC" : "LS";
	case BiquadType::HighShelf: return _shelfUsesCenterFreq ? "HSC" : "HS";
	}
	return {};
}

QString BiquadFilter::toConfigLine() const
{
	QString line = "Filter: ON " + typeToken();
	if (_widthKind == WidthKind::SlopeDb)
		line += " " + formatValue(_width) + " dB";
	line += " Fc " + formatFrequencyForConfig(_fc) + " Hz";
	if (hasGain())
		line += " Gain " + formatValue(_gain) + " dB";
	if (_widthKind == WidthKind::Q)
		line += " Q " + formatValue(_width);
	else if (_widthKind == WidthKind::BandwidthOct)
		line += " BW Oct " + formatValue(_width);
	return line;
}

QString BiquadFilter::displayName() const
{
	QString name = typeToken() + ": " + formatValue(_fc) + " Hz";
	if (hasGain())
		name += QString(", %1%2 dB").arg(_gain > 0 ? "+" : "", formatValue(_gain));

	switch (_widthKind)
	{
	case WidthKind::Q:            name += ", Q=" + formatValue(_width); break;
	case WidthKind::BandwidthOct: name += ", BW=" + formatValue(_width) + " oct"; break;
	case WidthKind::SlopeDb:      name += ", slope " + formatValue(_width) + " dB"; break;
	case WidthKind::Default:      break;
	}
	return name;
}

double BiquadCoefficients::gainDbAt(double frequency, double sampleRate) const
{
	const double omega = 2.0 * std::numbers::pi * frequency / sampleRate;
	const double cs = std::cos(omega);
	const double sn = std::sin(omega);

	// Evaluate numerator at z = e^(j*omega)
	const double numReal = b0 + b1 * cs + b2 * std::cos(2.0 * omega);
	const double numImag = b1 * sn + b2 * std::sin(2.0 * omega);
	const double numMag = std::sqrt(numReal * numReal + numImag * numImag);

	// Evaluate denominator at z = e^(j*omega)
	const double denReal = a0 + a1 * cs + a2 * std::cos(2.0 * omega);
	const double denImag = a1 * sn + a2 * std::sin(2.0 * omega);
	const double denMag = std::sqrt(denReal * denReal + denImag * denImag);

	return 20.0 * std::log10(numMag / denMag);
}

BiquadCoefficients BiquadFilter::coefficients(double sampleRate) const
{
	const double A = std::pow(10.0, _gain / 40.0); // Used only by the types that have a gain
	const double shelfFactor = A + 1.0 / A; // The cookbook relates the slope S of a shelf to Q: 1/Q^2 = shelfFactor * (1/S - 1) + 2

	double inverseS = 1.0 / 0.9; // E-APO's default
	if (_widthKind == WidthKind::SlopeDb)
		inverseS = 12.0 / _width; // E-APO's 12 dB per octave stand for S = 1
	else if (_widthKind == WidthKind::Q)
		inverseS = (1.0 / (_width * _width) - 2.0) / shelfFactor + 1.0;

	double centerFrequency = _fc;
	if (isShelf() && !_shelfUsesCenterFreq && _widthKind != WidthKind::Default) // E-APO ignores the difference if no width is given
	{
		// Fc is the corner of an idealized shelf: its slope is a straight line of S * 40 * log10(2), or about S * 12, dB per octave.
		// The corner is the end of that line at full gain, and the center is halfway along it.
		const double slopeOctaves = std::abs(_gain) * inverseS / (40.0 * std::log10(2.0));
		centerFrequency *= std::exp2((_type == BiquadType::LowShelf ? slopeOctaves : -slopeOctaves) / 2.0);
	}

	const double w0 = 2.0 * std::numbers::pi * centerFrequency / sampleRate;
	const double cosW0 = std::cos(w0);
	const double sinW0 = std::sin(w0);

	double inverseQ = _type == BiquadType::Notch ? 1.0 / 30.0 : std::numbers::sqrt2; // E-APO's defaults. Peaking and all-pass always have a width.
	if (_widthKind == WidthKind::Q)
		inverseQ = 1.0 / _width;
	else if (_widthKind == WidthKind::BandwidthOct)
		inverseQ = 2.0 * std::sinh(std::numbers::ln2 / 2.0 * _width * w0 / sinW0);
	else if (isShelf())
		inverseQ = std::sqrt(shelfFactor * (inverseS - 1.0) + 2.0);
	const double alpha = sinW0 / 2.0 * inverseQ;

	switch (_type)
	{
	case BiquadType::Peaking:
		return { 1.0 + alpha * A, -2.0 * cosW0, 1.0 - alpha * A,   1.0 + alpha / A, -2.0 * cosW0, 1.0 - alpha / A };
	case BiquadType::LowPass:
		return { (1.0 - cosW0) / 2.0, 1.0 - cosW0, (1.0 - cosW0) / 2.0,   1.0 + alpha, -2.0 * cosW0, 1.0 - alpha };
	case BiquadType::HighPass:
		return { (1.0 + cosW0) / 2.0, -1.0 - cosW0, (1.0 + cosW0) / 2.0,   1.0 + alpha, -2.0 * cosW0, 1.0 - alpha };
	case BiquadType::BandPass: // The variant with a peak gain of 0 dB
		return { alpha, 0.0, -alpha,   1.0 + alpha, -2.0 * cosW0, 1.0 - alpha };
	case BiquadType::Notch:
		return { 1.0, -2.0 * cosW0, 1.0,   1.0 + alpha, -2.0 * cosW0, 1.0 - alpha };
	case BiquadType::AllPass:
		return { 1.0 - alpha, -2.0 * cosW0, 1.0 + alpha,   1.0 + alpha, -2.0 * cosW0, 1.0 - alpha };
	case BiquadType::LowShelf:
	case BiquadType::HighShelf:
	{
		// A high shelf is a low shelf mirrored in frequency: the signs of cos(w0), b1 and a1 are inverted
		const double mirror = _type == BiquadType::LowShelf ? 1.0 : -1.0;
		const double c = mirror * cosW0;
		const double sum = A + 1.0, difference = A - 1.0;
		const double damping = 2.0 * std::sqrt(A) * alpha;
		return {
			A * (sum - difference * c + damping), mirror * 2.0 * A * (difference - sum * c), A * (sum - difference * c - damping),
			sum + difference * c + damping, mirror * -2.0 * (difference + sum * c), sum + difference * c - damping
		};
	}
	}
	return {};
}

QString CommentLine::toConfigLine() const
{
	return _text;
}

QString CommentLine::displayName() const
{
	return "# " + _text;
}

QString UnsupportedFilter::toConfigLine() const
{
	return _originalLine;
}

QString UnsupportedFilter::displayName() const
{
	return (_noOp ? "[Ignored] " : "[Unsupported] ") + _originalLine;
}

std::vector<double> calculateFrequencyResponse(
	const std::vector<FilterUniquePtr>& filters,
	const std::vector<double>& frequencies,
	double sampleRate)
{
	std::vector<double> response(frequencies.size(), 0.0);

	for (const auto& filter : filters)
	{
		if (!filter->isEnabled())
			continue;

		if (auto* preamp = dynamic_cast<PreampFilter*>(filter.get()))
		{
			// Preamp just adds a constant gain
			for (size_t i = 0; i < response.size(); ++i)
				response[i] += preamp->gain();
		}
		else if (auto* biquad = dynamic_cast<BiquadFilter*>(filter.get()))
		{
			const BiquadCoefficients coef = biquad->coefficients(sampleRate);
			for (size_t i = 0; i < frequencies.size(); ++i)
				response[i] += coef.gainDbAt(frequencies[i], sampleRate);
		}
		// Unsupported filters and comments contribute nothing
	}

	return response;
}
