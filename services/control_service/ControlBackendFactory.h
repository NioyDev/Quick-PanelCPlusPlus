#pragma once

#include "IControlBackend.h"

#include <memory>

std::unique_ptr<IControlBackend> createControlBackend();
