#pragma once

#include "IBluetoothBackend.h"

class WinSystemBluetoothControl final : public IBluetoothBackend {
public:
    BluetoothSnapshot readSnapshot() override;
    bool isPowered() override;
    bool setPowered(bool enabled) override;
    QList<BluetoothDeviceInfo> knownDevices() override;
    bool connectDevice(const QString& mac) override;
    bool disconnectDevice(const QString& mac) override;
    bool openBluetoothSettings() override;
    bool restartAdapter() override;
};