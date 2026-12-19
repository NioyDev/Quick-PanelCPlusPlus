#pragma once

#include "IBluetoothBackend.h"

#include <memory>

std::unique_ptr<IBluetoothBackend> createBluetoothBackend();
