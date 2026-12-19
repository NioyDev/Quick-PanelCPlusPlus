#pragma once

#include "IControlBackend.h"

#include <winrt/Windows.Media.Control.h>

#include <mutex>
#include <string>

class ControlBackendWin final : public IControlBackend {
public:
	~ControlBackendWin() override;
	ControlSnapshot readSnapshot() override;
	bool setVolume(int volumePercent, QString* error = nullptr) override;
	bool runMediaCommand(const QString& command, QString* error = nullptr) override;

private:
	MediaInfo readMediaInfo(QString* error = nullptr);
	QString saveThumbnail(const winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties& properties);

	std::mutex m_artMutex;
	std::wstring m_lastArtPath;
	std::wstring m_lastArtKey;
};
