#pragma once

#include <optional>

#include <QList>
#include <QString>

enum class BatteryState { Unknown, Charging, Discharging, Full, NotCharging };
enum class PowerProfile { PowerSaver, Balanced, Performance };

struct BatteryInfo {
	using State = BatteryState;

	bool present = false;
	int capacityPercent = 0;
	BatteryState state = BatteryState::Unknown;
	std::optional<double> healthPercent;
	std::optional<double> powerWatts;
	std::optional<double> temperatureCelsius;
	std::optional<int> remainingMinutes;
};

struct BatterySnapshot {
	BatteryInfo battery;
	QList<PowerProfile> availableProfiles;
	std::optional<PowerProfile> currentProfile;
	bool available = false;
	QString reason;
};
