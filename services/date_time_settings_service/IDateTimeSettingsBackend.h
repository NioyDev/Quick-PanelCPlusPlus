#pragma once

#include <QString>

class IDateTimeSettingsBackend {
public:
	virtual ~IDateTimeSettingsBackend() = default;
	virtual bool openDateTimeSettings(QString* error = nullptr) = 0;
};
