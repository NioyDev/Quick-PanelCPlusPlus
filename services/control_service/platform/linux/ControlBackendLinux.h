#pragma once

#include "IControlBackend.h"

class ControlBackendLinux final : public IControlBackend {
public:
	ControlSnapshot readSnapshot() override;
	bool setVolume(int volumePercent, QString* error = nullptr) override;
	bool runMediaCommand(const QString& command, QString* error = nullptr) override;

private:
	bool runCommand(const QString& program, const QStringList& arguments,
		QString* standardOutput, QString* error, int timeoutMs = 3000) const;
	MediaInfo readMediaInfo() const;
};
