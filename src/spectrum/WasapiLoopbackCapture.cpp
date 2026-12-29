#include "WasapiLoopbackCapture.h"

#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>

#include <algorithm>
#include <memory>

using namespace std::chrono_literals;
using Microsoft::WRL::ComPtr;

// If readNewAudio() is not called for longer than this, the newest audio is lost: Windows keeps the oldest
inline constexpr auto CaptureBufferDuration = 1s;
inline constexpr auto DeviceCheckInterval = 1s;
// Several times the usual interval between packets (10 ms), so that a short pause between two of them is not taken for silence
inline constexpr auto MaxPacketInterval = 50ms;

struct CoTaskMemDeleter {
	void operator()(void* memory) const { CoTaskMemFree(memory); }
};
using MixFormat = std::unique_ptr<WAVEFORMATEX, CoTaskMemDeleter>;

static HRESULT getDefaultDevice(ComPtr<IMMDevice>& device)
{
	ComPtr<IMMDeviceEnumerator> enumerator;
	if (const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)); FAILED(hr))
		return hr;

	return enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
}

// Empty on failure
static std::wstring getDeviceId(IMMDevice& device)
{
	LPWSTR id = nullptr;
	if (FAILED(device.GetId(&id)))
		return {};

	const std::unique_ptr<WCHAR, CoTaskMemDeleter> idOwner{ id };
	return id;
}

static HRESULT activateAudioClient(IMMDevice& device, ComPtr<IAudioClient>& audioClient, MixFormat& format)
{
	if (const HRESULT hr = device.Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &audioClient); FAILED(hr))
		return hr;

	WAVEFORMATEX* mixFormat = nullptr;
	const HRESULT hr = audioClient->GetMixFormat(&mixFormat);
	format.reset(mixFormat);
	return hr;
}

static bool isFloatFormat(const WAVEFORMATEX& format)
{
	if (format.wBitsPerSample != 32)
		return false;

	return format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (format.wFormatTag == WAVE_FORMAT_EXTENSIBLE
		&& reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format).SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
}

ComInitializer::ComInitializer() : _result{ CoInitialize(nullptr) }
{
}

ComInitializer::~ComInitializer()
{
	// S_FALSE (already initialized) still requires balancing; RPC_E_CHANGED_MODE must not be balanced
	if (SUCCEEDED(_result))
		CoUninitialize();
}

uint32_t WasapiLoopbackCapture::defaultDeviceSampleRate()
{
	const ComInitializer com;

	ComPtr<IMMDevice> device;
	ComPtr<IAudioClient> audioClient;
	MixFormat format;
	if (FAILED(getDefaultDevice(device)) || FAILED(activateAudioClient(*device.Get(), audioClient, format)))
		return 0;

	return format->nSamplesPerSec;
}

HRESULT WasapiLoopbackCapture::readNewAudio(std::vector<float>& samples)
{
	samples.clear();

	const auto now = Clock::now();
	if (now - _lastDeviceCheck >= DeviceCheckInterval)
	{
		_lastDeviceCheck = now;

		ComPtr<IMMDevice> device;
		if (const HRESULT hr = getDefaultDevice(device); FAILED(hr))
			_status = hr;
		else if (FAILED(_status) || getDeviceId(*device.Get()) != _deviceId)
			_status = connectTo(*device.Get());
	}

	if (SUCCEEDED(_status))
	{
		_status = readPackets(samples);
		if (FAILED(_status) && _lastDeviceCheck != now) // Not if it was just checked: that would reconnect in every call
			_lastDeviceCheck = {}; // The next call connects again at once
	}

	if (FAILED(_status))
	{
		samples.clear();
		return _status;
	}

	if (!samples.empty())
	{
		_lastPacketTime = now;
		_filledUntil = now;
	}
	else if (now - _lastPacketTime >= MaxPacketInterval)
	{
		const std::chrono::duration<double> silence = std::min<Clock::duration>(now - _filledUntil, CaptureBufferDuration);
		samples.resize(static_cast<size_t>(silence.count() * _sampleRate) * _channelCount, 0.0f);
		_filledUntil = now;
	}

	return S_OK;
}

HRESULT WasapiLoopbackCapture::connectTo(IMMDevice& device)
{
	_captureClient.Reset();
	_audioClient.Reset();

	MixFormat format;
	if (const HRESULT hr = activateAudioClient(device, _audioClient, format); FAILED(hr))
		return hr;

	// The mix format of the Windows audio engine is always float
	if (!isFloatFormat(*format))
		return AUDCLNT_E_UNSUPPORTED_FORMAT;

	using ReferenceTime = std::chrono::duration<REFERENCE_TIME, std::ratio<1, 10'000'000>>;
	if (const HRESULT hr = _audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
		ReferenceTime{ CaptureBufferDuration }.count(), 0, format.get(), nullptr); FAILED(hr))
		return hr;

	if (const HRESULT hr = _audioClient->GetService(IID_PPV_ARGS(&_captureClient)); FAILED(hr))
		return hr;

	if (const HRESULT hr = _audioClient->Start(); FAILED(hr))
		return hr;

	_deviceId = getDeviceId(device);
	_sampleRate = format->nSamplesPerSec;
	_channelCount = format->nChannels;
	_lastPacketTime = Clock::now();
	_filledUntil = _lastPacketTime;
	return S_OK;
}

HRESULT WasapiLoopbackCapture::readPackets(std::vector<float>& samples)
{
	while (true)
	{
		UINT32 packetFrames = 0;
		if (const HRESULT hr = _captureClient->GetNextPacketSize(&packetFrames); FAILED(hr) || packetFrames == 0)
			return hr;

		BYTE* data = nullptr;
		DWORD flags = 0;
		if (const HRESULT hr = _captureClient->GetBuffer(&data, &packetFrames, &flags, nullptr, nullptr); FAILED(hr))
			return hr;

		const size_t sampleCount = size_t{ packetFrames } * _channelCount;
		if (flags & AUDCLNT_BUFFERFLAGS_SILENT) // The data is undefined then
			samples.resize(samples.size() + sampleCount, 0.0f);
		else
			samples.insert(samples.end(), reinterpret_cast<const float*>(data), reinterpret_cast<const float*>(data) + sampleCount);

		if (const HRESULT hr = _captureClient->ReleaseBuffer(packetFrames); FAILED(hr))
			return hr;
	}
}
