#include "SpectrumSource.h"

#include <algorithm>
#include <cstdint>

void SpectrumSource::update(double smoothingOctaves, double fallSpeed)
{
	if (const HRESULT hr = _capture.readNewAudio(_samples); FAILED(hr))
	{
		_errorText = QString("Can't capture audio (error 0x%1), trying again...").arg((uint32_t)hr, 8, 16, QChar('0'));
		return;
	}
	_errorText.clear();

	if (!_analyzer || _analyzer->sampleRate() != _capture.sampleRate() || _analyzer->channelCount() != _capture.channelCount())
	{
		_analyzer.emplace(_capture.sampleRate(), _capture.channelCount());
		_frequencies = _analyzer->frequencies();
		_levels.assign(_frequencies.size(), SpectrumAnalyzer::MinLevelDb);
	}

	_analyzer->pushSamples(_samples);
	const std::vector<double>& currentLevels = _analyzer->computeSpectrumDb(smoothingOctaves);

	const auto now = std::chrono::steady_clock::now();
	const double maxFall = fallSpeed * std::chrono::duration<double>(now - _lastUpdateTime).count();
	_lastUpdateTime = now;
	for (size_t i = 0; i < _levels.size(); ++i)
		_levels[i] = std::max(currentLevels[i], _levels[i] - maxFall);
}
