#pragma once

#include "BatteryTypes.h"

#include <QJsonObject>
#include <optional>

QString powerProfileName(PowerProfile profile);
std::optional<PowerProfile> powerProfileFromName(const QString& name);
QJsonObject batterySnapshotToJson(const BatterySnapshot& snapshot);
bool batterySnapshotFromJson(const QJsonObject& json, BatterySnapshot& snapshot);
