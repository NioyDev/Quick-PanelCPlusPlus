#pragma once

#include "BatteryTypes.h"
#include "ServiceTypes.h"

#include <QObject>

class ISystemBattery : public QObject {
    Q_OBJECT

public:
    explicit ISystemBattery(QObject* parent = nullptr) : QObject(parent) {}
    ~ISystemBattery() override = default;

    virtual BatteryInfo readBattery() = 0;
    virtual QList<PowerProfile> availableProfiles() = 0;
    virtual std::optional<PowerProfile> currentProfile() = 0;
    virtual bool setProfile(PowerProfile profile) = 0;

signals:
    void batteryInfoChanged(const BatteryInfo& info);
    void availabilityChanged(bool available, const QString& reason);
    void serviceStateChanged(ServiceState state, const QString& reason);
};
