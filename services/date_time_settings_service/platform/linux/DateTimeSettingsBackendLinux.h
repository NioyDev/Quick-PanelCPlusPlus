#pragma once

#include "IDateTimeSettingsBackend.h"

class DateTimeSettingsBackendLinux final : public IDateTimeSettingsBackend {
public:
	bool openDateTimeSettings(QString* error = nullptr) override;
};
