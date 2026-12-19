#include <iostream>
#include <QApplication>

#include "UI/MainWindow.h"
#include "Factorys/SystemKeyFactory.h"
#include "Factorys/SystemDateTimeSettingsLauncherFactory.h"
#include "app_ui/ServiceManager.h"

int main(int argc, char** argv)
{
    std::cout << "Inicio Quick Panel\n";
    QApplication app(argc, argv);

    ServiceManager serviceManager;
    auto systemControl = serviceManager.control();
    auto systemBattery = serviceManager.battery();
    auto systemBluetooth = serviceManager.bluetooth();
    auto systemDisplayBrightness = serviceManager.displayBrightness();
    auto systemKey = SystemKeyFactory::create();
    auto systemDateTimeSettings = SystemDateTimeSettingsLauncherFactory::create();

    MainWindow window(systemControl, systemKey, systemBattery, systemBluetooth,
        systemDisplayBrightness, systemDateTimeSettings);
    QObject::connect(&serviceManager, &ServiceManager::serviceStateChanged, &window,
        [&window](ServiceState state, const QString&) {
            if (state == ServiceState::Connected || state == ServiceState::Unavailable
                || state == ServiceState::Failed)
                window.show();
        });
    serviceManager.start();

    const int result = app.exec();
    serviceManager.shutdown();
    return result;
}
