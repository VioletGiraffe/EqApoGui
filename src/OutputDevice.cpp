#include "OutputDevice.h"

#include <propsys.h>

#include <QStringList>

#include <algorithm>

using Microsoft::WRL::ComPtr;

// The two names that E-APO reads for a device
inline constexpr PROPERTYKEY DeviceNameKey{ { 0xb3f8fa53, 0x0004, 0x438e, { 0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc } }, 6 };
inline constexpr PROPERTYKEY ConnectionNameKey{ { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 2 };

static HRESULT createDeviceEnumerator(ComPtr<IMMDeviceEnumerator>& enumerator)
{
	return CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
}

// Empty on failure
static QString readStringProperty(IPropertyStore& properties, const PROPERTYKEY& key)
{
	PROPVARIANT value;
	PropVariantInit(&value);
	QString text;
	if (SUCCEEDED(properties.GetValue(key, &value)) && value.vt == VT_LPWSTR)
		text = QString::fromWCharArray(value.pwszVal);
	PropVariantClear(&value);
	return text;
}

static bool matchesDevicePattern(const QString& pattern, IMMDevice& device)
{
	ComPtr<IPropertyStore> properties;
	if (FAILED(device.OpenPropertyStore(STGM_READ, &properties)))
		return false;

	const QString names = readStringProperty(*properties.Get(), DeviceNameKey) + ' ' + readStringProperty(*properties.Get(), ConnectionNameKey);
	const QString id = QString::fromStdWString(getDeviceId(device)); // "{0.0.0.00000000}.<GUID>"
	return matchesDevicePattern(pattern, names, id.section('.', -1));
}

// 0 on failure
static uint32_t getSampleRate(IMMDevice& device)
{
	ComPtr<IAudioClient> audioClient;
	MixFormat format;
	return SUCCEEDED(activateAudioClient(device, audioClient, format)) ? format->nSamplesPerSec : 0;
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

HRESULT getDefaultOutputDevice(ComPtr<IMMDevice>& device)
{
	ComPtr<IMMDeviceEnumerator> enumerator;
	if (const HRESULT hr = createDeviceEnumerator(enumerator); FAILED(hr))
		return hr;

	return enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
}

std::wstring getDeviceId(IMMDevice& device)
{
	LPWSTR id = nullptr;
	if (FAILED(device.GetId(&id)))
		return {};

	const std::unique_ptr<WCHAR, CoTaskMemDeleter> idOwner{ id };
	return id;
}

HRESULT activateAudioClient(IMMDevice& device, ComPtr<IAudioClient>& audioClient, MixFormat& format)
{
	if (const HRESULT hr = device.Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &audioClient); FAILED(hr))
		return hr;

	WAVEFORMATEX* mixFormat = nullptr;
	const HRESULT hr = audioClient->GetMixFormat(&mixFormat);
	format.reset(mixFormat);
	return hr;
}

bool matchesDevicePattern(const QString& pattern, const QString& deviceNames, const QString& deviceGuid)
{
	// Alternatives separated by ';', each a list of words that must all occur, in any order
	const QStringList alternatives = pattern.trimmed().split(';');
	return std::ranges::any_of(alternatives, [&](const QString& alternative) {
		const QStringList words = alternative.split(' ', Qt::SkipEmptyParts);
		if (words.size() == 1 && words.front().compare("all", Qt::CaseInsensitive) == 0)
			return true;

		return !words.isEmpty() && std::ranges::all_of(words, [&](const QString& word) {
			// The GUID counts only for words with a brace
			return deviceNames.contains(word, Qt::CaseInsensitive) || (word.contains('{') && deviceGuid.contains(word, Qt::CaseInsensitive));
		});
	});
}

uint32_t outputDeviceSampleRate(const QString& devicePattern)
{
	const ComInitializer com;

	ComPtr<IMMDeviceEnumerator> enumerator;
	if (FAILED(createDeviceEnumerator(enumerator)))
		return 0;

	ComPtr<IMMDevice> defaultDevice;
	if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice)))
		return 0; // There is no active output device at all

	if (devicePattern.isEmpty() || matchesDevicePattern(devicePattern, *defaultDevice.Get()))
		return getSampleRate(*defaultDevice.Get());

	ComPtr<IMMDeviceCollection> devices;
	UINT deviceCount = 0;
	if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)))
		devices->GetCount(&deviceCount);

	for (UINT i = 0; i < deviceCount; ++i)
	{
		ComPtr<IMMDevice> device;
		if (FAILED(devices->Item(i, &device)) || !matchesDevicePattern(devicePattern, *device.Get()))
			continue;
		if (const uint32_t sampleRate = getSampleRate(*device.Get()); sampleRate != 0)
			return sampleRate;
	}

	return getSampleRate(*defaultDevice.Get());
}
