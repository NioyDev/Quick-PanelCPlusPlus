#pragma once

#include "IDateTimeSettingsBackend.h"

#include <memory>

std::unique_ptr<IDateTimeSettingsBackend> createDateTimeSettingsBackend();
