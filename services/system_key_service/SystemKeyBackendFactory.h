#pragma once

#include "ISystemKeyBackend.h"

#include <memory>

std::unique_ptr<ISystemKeyBackend> createSystemKeyBackend();
