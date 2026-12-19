#include "ControlBackendWin.h"

#include "ControlBackendFactory.h"

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QUuid>

#include <algorithm>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;

Q_LOGGING_CATEGORY(controlBackendWinLog, "quickpanel.control.windows")

namespace {
class WinRtApartment final {
public:
	WinRtApartment()
	{
		try {
			winrt::init_apartment(winrt::apartment_type::multi_threaded);
			m_initialized = true;
		} catch (const winrt::hresult_error& error) {
			if (error.code() != RPC_E_CHANGED_MODE)
				throw;
		}
	}

	~WinRtApartment()
	{
		if (m_initialized)
			winrt::uninit_apartment();
	}

private:
	bool m_initialized = false;
};

bool readEndpointVolume(int& volumePercent, QString* error)
{
	using Microsoft::WRL::ComPtr;
	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(enumerator.GetAddressOf()));
	if (FAILED(hr)) {
		if (error)
			*error = QStringLiteral("Unable to create the audio device enumerator (0x%1)")
				.arg(static_cast<qulonglong>(hr), 0, 16);
		return false;
	}

	ComPtr<IMMDevice> device;
	hr = enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, device.GetAddressOf());
	if (FAILED(hr)) {
		if (error)
			*error = QStringLiteral("No default audio output device is available (0x%1)")
				.arg(static_cast<qulonglong>(hr), 0, 16);
		return false;
	}

	ComPtr<IAudioEndpointVolume> endpoint;
	hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
		reinterpret_cast<void**>(endpoint.GetAddressOf()));
	if (FAILED(hr)) {
		if (error)
			*error = QStringLiteral("Unable to access the default device volume (0x%1)")
				.arg(static_cast<qulonglong>(hr), 0, 16);
		return false;
	}

	float scalar = 0.0f;
	hr = endpoint->GetMasterVolumeLevelScalar(&scalar);
	if (FAILED(hr)) {
		if (error)
			*error = QStringLiteral("Unable to read the default device volume (0x%1)")
				.arg(static_cast<qulonglong>(hr), 0, 16);
		return false;
	}
	volumePercent = std::clamp(static_cast<int>(scalar * 100.0f + 0.5f), 0, 100);
	return true;
}

bool setEndpointVolume(int volumePercent, QString* error)
{
	using Microsoft::WRL::ComPtr;
	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(enumerator.GetAddressOf()));
	ComPtr<IMMDevice> device;
	if (SUCCEEDED(hr))
		hr = enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, device.GetAddressOf());
	ComPtr<IAudioEndpointVolume> endpoint;
	if (SUCCEEDED(hr))
		hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
			reinterpret_cast<void**>(endpoint.GetAddressOf()));
	if (SUCCEEDED(hr)) {
		const float scalar = static_cast<float>(std::clamp(volumePercent, 0, 100)) / 100.0f;
		hr = endpoint->SetMasterVolumeLevelScalar(scalar, nullptr);
	}
	if (FAILED(hr) && error) {
		*error = QStringLiteral("Unable to set the default device volume (0x%1)")
			.arg(static_cast<qulonglong>(hr), 0, 16);
	}
	return SUCCEEDED(hr);
}
}

ControlBackendWin::~ControlBackendWin()
{
	std::lock_guard<std::mutex> lock(m_artMutex);
	if (!m_lastArtPath.empty())
		QFile::remove(QString::fromStdWString(m_lastArtPath));
}

ControlSnapshot ControlBackendWin::readSnapshot()
{
	WinRtApartment apartment;
	ControlSnapshot snapshot;
	QString error;
	snapshot.volumeAvailable = readEndpointVolume(snapshot.volumePercent, &error);
	snapshot.volumeReason = snapshot.volumeAvailable ? QString() : error;
	snapshot.media = readMediaInfo(&error);
	if (!error.isEmpty())
		qCWarning(controlBackendWinLog) << "Unable to read system media session:" << error;
	return snapshot;
}

bool ControlBackendWin::setVolume(int volumePercent, QString* error)
{
	WinRtApartment apartment;
	return setEndpointVolume(volumePercent, error);
}

bool ControlBackendWin::runMediaCommand(const QString& command, QString* error)
{
	WinRtApartment apartment;
	try {
		auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
		if (!manager) {
			if (error)
				*error = QStringLiteral("Windows returned no media session manager");
			return false;
		}
		auto session = manager.GetCurrentSession();
		if (!session) {
			if (error)
				*error = QStringLiteral("There is no active media session");
			return false;
		}

		bool success = false;
		if (command == QLatin1String("previous"))
			success = session.TrySkipPreviousAsync().get();
		else if (command == QLatin1String("next"))
			success = session.TrySkipNextAsync().get();
		else if (command == QLatin1String("play-pause"))
			success = session.TryTogglePlayPauseAsync().get();
		else {
			if (error)
				*error = QStringLiteral("Unsupported media command");
			return false;
		}
		if (!success && error)
			*error = QStringLiteral("The current media session rejected the command");
		return success;
	} catch (const winrt::hresult_error& exception) {
		if (error)
			*error = QString::fromWCharArray(exception.message().c_str());
		return false;
	}
}

MediaInfo ControlBackendWin::readMediaInfo(QString* error)
{
	MediaInfo media;
	try {
		auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
		if (!manager)
			return media;
		auto session = manager.GetCurrentSession();
		if (!session)
			return media;

		const auto playbackInfo = session.GetPlaybackInfo();
		if (!playbackInfo)
			return media;

		const auto playbackStatus = playbackInfo.PlaybackStatus();
		media.isPlaying = playbackStatus == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
		media.sessionActive = media.isPlaying
			|| playbackStatus == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused;
		if (!media.sessionActive)
			return media;

		auto properties = session.TryGetMediaPropertiesAsync().get();
		if (!properties)
			return media;
		media.title = QString::fromStdWString(std::wstring(properties.Title()));
		media.artist = QString::fromStdWString(std::wstring(properties.Artist()));
		media.artPath = saveThumbnail(properties);
	} catch (const winrt::hresult_error& exception) {
		if (error)
			*error = QString::fromWCharArray(exception.message().c_str());
		qCWarning(controlBackendWinLog) << "GSMTC snapshot failed:" << exception.code();
	}
	return media;
}

QString ControlBackendWin::saveThumbnail(
	const GlobalSystemMediaTransportControlsSessionMediaProperties& properties)
{
	const std::wstring artKey = std::wstring(properties.Title()) + L'\n'
		+ std::wstring(properties.Artist());
	{
		std::lock_guard<std::mutex> lock(m_artMutex);
		if (artKey == m_lastArtKey && !m_lastArtPath.empty())
			return QString::fromStdWString(m_lastArtPath);
	}

	const auto thumbnail = properties.Thumbnail();
	if (!thumbnail)
		return {};

	try {
		auto stream = thumbnail.OpenReadAsync().get();
		if (!stream || stream.Size() == 0 || stream.Size() > 8U * 1024U * 1024U)
			return {};
		const uint32_t size = static_cast<uint32_t>(stream.Size());
		Buffer buffer(size);
		stream.ReadAsync(buffer, size, InputStreamOptions::None).get();
		DataReader reader = DataReader::FromBuffer(buffer);
		std::vector<uint8_t> bytes(buffer.Length());
		reader.ReadBytes(bytes);

		const QString path = QDir::temp().filePath(
			QStringLiteral("quickpanel_media_%1.jpg").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly) || file.write(reinterpret_cast<const char*>(bytes.data()),
			static_cast<qint64>(bytes.size())) != static_cast<qint64>(bytes.size()))
			return {};
		file.close();

		std::lock_guard<std::mutex> lock(m_artMutex);
		if (!m_lastArtPath.empty())
			QFile::remove(QString::fromStdWString(m_lastArtPath));
		m_lastArtPath = path.toStdWString();
		m_lastArtKey = artKey;
		return path;
	} catch (const winrt::hresult_error& exception) {
		qCWarning(controlBackendWinLog) << "Unable to read media thumbnail:" << exception.code();
		return {};
	}
}

std::unique_ptr<IControlBackend> createControlBackend()
{
	return std::make_unique<ControlBackendWin>();
}
