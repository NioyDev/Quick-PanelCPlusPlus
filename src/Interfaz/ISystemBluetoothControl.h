#pragma once

#include "BluetoothTypes.h"

#include <QElapsedTimer>
#include <QString>
#include <QThread>

#include <functional>

class ISystemBluetoothControl {
public:
    virtual ~ISystemBluetoothControl() = default;

    using PowerChangeCallback = std::function<void(bool success, bool powered)>;

    virtual bool isPowered() = 0;
    virtual bool setPowered(bool enabled) = 0;
    virtual bool setPoweredAsync(bool enabled, PowerChangeCallback callback) {
        const bool accepted = setPowered(enabled);
        if (!accepted) {
            if (callback)
                callback(false, isPowered());
            return false;
        }

        QElapsedTimer timer;
        timer.start();
        while (isPowered() != enabled && timer.elapsed() < 5000)
            QThread::msleep(100);

        const bool powered = isPowered();
        const bool success = powered == enabled;
        if (callback)
            callback(success, powered);
        return true;
    }
    virtual QList<BluetoothDeviceInfo> knownDevices() = 0;
    virtual bool connectDevice(const QString& mac) = 0;
    virtual bool disconnectDevice(const QString& mac) = 0;
    virtual bool openBluetoothSettings() = 0;
    virtual bool restartAdapter() = 0;
};