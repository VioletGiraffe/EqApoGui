#include "SpectrumSource.h"

#include <algorithm>

HRESULT SpectrumSource::update(double smoothingOctaves, double fallSpeed)
{
	if (const HRESULT hr = _capture.readNewAudio(_samples); FAILED(hr))
		return hr;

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

	return S_OK;
}
