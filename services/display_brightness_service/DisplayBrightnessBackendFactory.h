#pragma once

#include "IDisplayBrightnessBackend.h"

#include <memory>

std::unique_ptr<IDisplayBrightnessBackend> createDisplayBrightnessBackend();
