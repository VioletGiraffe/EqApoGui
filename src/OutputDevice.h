#pragma once

#include <Windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <QString>

#include <cstdint>
#include <memory>
#include <string>

// Access to the audio output devices of Windows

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

struct CoTaskMemDeleter {
	void operator()(void* memory) const { CoTaskMemFree(memory); }
};
using MixFormat = std::unique_ptr<WAVEFORMATEX, CoTaskMemDeleter>;

HRESULT getDefaultOutputDevice(Microsoft::WRL::ComPtr<IMMDevice>& device);
// Empty on failure
[[nodiscard]] std::wstring getDeviceId(IMMDevice& device);
HRESULT activateAudioClient(IMMDevice& device, Microsoft::WRL::ComPtr<IAudioClient>& audioClient, MixFormat& format);

// Whether the lines below "Device: <pattern>" apply to a device in E-APO.
// deviceNames: its device name and connection name, separated by a space. deviceGuid: with braces.
[[nodiscard]] bool matchesDevicePattern(const QString& pattern, const QString& deviceNames, const QString& deviceGuid);

// The rate at which E-APO processes a profile below "Device: <pattern>": that of the default output device if the pattern matches it,
// otherwise of the first active device that it matches. An empty pattern means that there is no Device line.
// The default device is also used if the pattern matches no active device. 0 on failure.
[[nodiscard]] uint32_t outputDeviceSampleRate(const QString& devicePattern);
