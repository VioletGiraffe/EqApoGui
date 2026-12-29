#pragma once

#include <Windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// Initializes COM on the current thread for as long as the object exists
class ComInitializer final {
public:
	ComInitializer();
	~ComInitializer();

	ComInitializer(const ComInitializer&) = delete;
	ComInitializer& operator=(const ComInitializer&) = delete;

private:
	const HRESULT _result;
};

// Captures what the default output device plays.
// Silence fills the time when nothing plays: Windows delivers no data then.
// Follows a change of the default device or of its format.
// Not exact in time: a pause is shortened if the same call also returns audio, and time without a connection is skipped.
class WasapiLoopbackCapture final {
public:
	// Replaces the contents of samples with the interleaved audio since the previous call, full scale is 1.0.
	// The first call connects to the device. After a failure, later calls connect again: the next one if possible, then once per second.
	HRESULT readNewAudio(std::vector<float>& samples);

	// Format of the last audio read. Can change with every successful readNewAudio().
	[[nodiscard]] uint32_t sampleRate() const { return _sampleRate; }
	[[nodiscard]] uint32_t channelCount() const { return _channelCount; }

	// Sample rate of the default output device's shared-mode mix format (the rate E-APO processes at), 0 on failure
	[[nodiscard]] static uint32_t defaultDeviceSampleRate();

private:
	using Clock = std::chrono::steady_clock;

	HRESULT connectTo(IMMDevice& device);
	HRESULT readPackets(std::vector<float>& samples);

private:
	ComInitializer _com; // Must be the first member: COM has to outlive the pointers below
	Microsoft::WRL::ComPtr<IAudioClient> _audioClient;
	Microsoft::WRL::ComPtr<IAudioCaptureClient> _captureClient;

	std::wstring _deviceId;
	uint32_t _sampleRate = 0;
	uint32_t _channelCount = 0;

	HRESULT _status = AUDCLNT_E_NOT_INITIALIZED; // Of the connection. The clients are only used if it is a success code.
	Clock::time_point _lastDeviceCheck;
	Clock::time_point _lastPacketTime;
	Clock::time_point _filledUntil; // The audio returned so far, including silence, ends here
};
