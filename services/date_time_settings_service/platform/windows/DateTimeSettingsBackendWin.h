#pragma once

#include "IDateTimeSettingsBackend.h"

class DateTimeSettingsBackendWin final : public IDateTimeSettingsBackend {
public:
	bool openDateTimeSettings(QString* error = nullptr) override;
};
