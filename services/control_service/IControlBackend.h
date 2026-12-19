#pragma once

#include "ControlTypes.h"

class IControlBackend {
public:
	virtual ~IControlBackend() = default;
	virtual ControlSnapshot readSnapshot() = 0;
	virtual bool setVolume(int volumePercent, QString* error = nullptr) = 0;
	virtual bool runMediaCommand(const QString& command, QString* error = nullptr) = 0;
};
