#pragma once

#include "Interfaz/ISystemBattery.h"
#ifdef _WIN32
#include "../../services/battery_service/platform/windows/WinSystemBattery.h"
#else
#include "UtilsWidgets/SystemBattery/LinuxSystemBattery.h"
#endif

#include <memory>

class QuickBatteryWindow;

class ControlBatteryFactory {
public:
    static std::shared_ptr<ISystemBattery> create() {
#ifdef _WIN32
        return std::make_shared<WinSystemBattery>();
#else
        return std::make_shared<ControlBatteryLinux>();
#endif
    }
};