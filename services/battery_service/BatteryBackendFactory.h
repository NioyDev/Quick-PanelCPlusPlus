#pragma once

#include "IBatteryBackend.h"

std::unique_ptr<IBatteryBackend> createBatteryBackend();
