#pragma once

#include "BluetoothBackendFactory.h"
#include "Interfaz/ISystemBluetoothControl.h"

#include <memory>

class SystemBluetoothControlFactory {
public:
    static std::shared_ptr<ISystemBluetoothControl> create() {
        return std::shared_ptr<ISystemBluetoothControl>(createBluetoothBackend());
    }
};