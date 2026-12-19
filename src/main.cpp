#include <iostream>
#include <QApplication>

#include "UI/MainWindow.h"
#include "Factorys/SystemControlFactory.h"
#include "Factorys/SystemKeyFactory.h"
#ifndef USE_MICROSERVICES
#include "Factorys/SystemBatteryFactory.h"
#include "Factorys/SystemDisplayBrightnessFactory.h"
#include "Factorys/SystemBluetoothControlFactory.h"
#else
#include "app_ui/ServiceManager.h"
#endif
#include "Factorys/SystemDateTimeSettingsLauncherFactory.h"

int main(int argc, char** argv)
{
    std::cout << "Inicio Quick Panel\n";
    QApplication app(argc, argv);

    auto systemControl = SystemControlFactory::create();
    auto systemKey = SystemKeyFactory::create();
#ifdef USE_MICROSERVICES
    ServiceManager serviceManager;
    std::shared_ptr<ISystemBattery> systemBattery = serviceManager.battery();
#else
    auto systemBattery = ControlBatteryFactory::create();
#endif
#ifdef USE_MICROSERVICES
    std::shared_ptr<ISystemBluetoothControl> systemBluetooth = serviceManager.bluetooth();
    std::shared_ptr<ISystemDisplayBrightness> systemDisplayBrightness = serviceManager.displayBrightness();
#else
    auto systemBluetooth = SystemBluetoothControlFactory::create();
    auto systemDisplayBrightness = SystemDisplayBrightnessFactory::create();
#endif
    auto systemDateTimeSettings = SystemDateTimeSettingsLauncherFactory::create();

    MainWindow window(systemControl, systemKey, systemBattery, systemBluetooth,
        systemDisplayBrightness, systemDateTimeSettings);
#ifdef USE_MICROSERVICES
    QObject::connect(&serviceManager, &ServiceManager::serviceStateChanged, &window,
        [&window](ServiceState state, const QString&) {
            if (state == ServiceState::Connected || state == ServiceState::Unavailable
                || state == ServiceState::Failed)
                window.show();
        });
    serviceManager.start();
#else
    window.show();
#endif

    const int result = app.exec();
#ifdef USE_MICROSERVICES
    serviceManager.shutdown();
#endif
    return result;
}
