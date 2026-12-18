#include "BatteryJson.h"

#include <QJsonArray>
#include <QJsonValue>

namespace {
QString batteryStateName(BatteryInfo::State state)
{
	switch (state) {
	case BatteryInfo::State::Charging: return QStringLiteral("charging");
	case BatteryInfo::State::Discharging: return QStringLiteral("discharging");
	case BatteryInfo::State::Full: return QStringLiteral("full");
	case BatteryInfo::State::NotCharging: return QStringLiteral("notCharging");
	case BatteryInfo::State::Unknown: return QStringLiteral("unknown");
	}
	return QStringLiteral("unknown");
}

BatteryInfo::State batteryStateFromName(const QString& name)
{
	if (name == QLatin1String("charging")) return BatteryInfo::State::Charging;
	if (name == QLatin1String("discharging")) return BatteryInfo::State::Discharging;
	if (name == QLatin1String("full")) return BatteryInfo::State::Full;
	if (name == QLatin1String("notCharging")) return BatteryInfo::State::NotCharging;
	return BatteryInfo::State::Unknown;
}

QJsonValue optionalNumber(const std::optional<double>& value)
{
	return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonValue optionalInteger(const std::optional<int>& value)
{
	return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}
}

QString powerProfileName(PowerProfile profile)
{
	switch (profile) {
	case PowerProfile::PowerSaver: return QStringLiteral("powerSaver");
	case PowerProfile::Balanced: return QStringLiteral("balanced");
	case PowerProfile::Performance: return QStringLiteral("performance");
	}
	return {};
}

std::optional<PowerProfile> powerProfileFromName(const QString& name)
{
	if (name == QLatin1String("powerSaver")) return PowerProfile::PowerSaver;
	if (name == QLatin1String("balanced")) return PowerProfile::Balanced;
	if (name == QLatin1String("performance")) return PowerProfile::Performance;
	return std::nullopt;
}

QJsonObject batterySnapshotToJson(const BatterySnapshot& snapshot)
{
	QJsonArray profiles;
	for (const PowerProfile profile : snapshot.availableProfiles)
		profiles.append(powerProfileName(profile));

	QJsonObject battery{
		{QStringLiteral("present"), snapshot.battery.present},
		{QStringLiteral("capacityPercent"), snapshot.battery.capacityPercent},
		{QStringLiteral("state"), batteryStateName(snapshot.battery.state)},
		{QStringLiteral("healthPercent"), optionalNumber(snapshot.battery.healthPercent)},
		{QStringLiteral("powerWatts"), optionalNumber(snapshot.battery.powerWatts)},
		{QStringLiteral("temperatureCelsius"), optionalNumber(snapshot.battery.temperatureCelsius)},
		{QStringLiteral("remainingMinutes"), optionalInteger(snapshot.battery.remainingMinutes)}
	};

	return {
		{QStringLiteral("available"), snapshot.available},
		{QStringLiteral("reason"), snapshot.reason},
		{QStringLiteral("battery"), battery},
		{QStringLiteral("availableProfiles"), profiles},
		{QStringLiteral("currentProfile"), snapshot.currentProfile
			? QJsonValue(powerProfileName(*snapshot.currentProfile)) : QJsonValue(QJsonValue::Null)}
	};
}

bool batterySnapshotFromJson(const QJsonObject& json, BatterySnapshot& snapshot)
{
	if (!json.value(QStringLiteral("battery")).isObject()
		|| !json.value(QStringLiteral("availableProfiles")).isArray()
		|| !json.value(QStringLiteral("available")).isBool())
		return false;

	const QJsonObject battery = json.value(QStringLiteral("battery")).toObject();
	if (!battery.value(QStringLiteral("present")).isBool()
		|| !battery.value(QStringLiteral("capacityPercent")).isDouble()
		|| !battery.value(QStringLiteral("state")).isString())
		return false;

	BatterySnapshot parsed;
	parsed.available = json.value(QStringLiteral("available")).toBool();
	parsed.reason = json.value(QStringLiteral("reason")).toString();
	parsed.battery.present = battery.value(QStringLiteral("present")).toBool();
	parsed.battery.capacityPercent = battery.value(QStringLiteral("capacityPercent")).toInt();
	parsed.battery.state = batteryStateFromName(battery.value(QStringLiteral("state")).toString());

	const auto readOptionalDouble = [&battery](const QString& key, std::optional<double>& target) {
		const QJsonValue value = battery.value(key);
		if (value.isNull()) {
			target.reset();
			return true;
		}
		if (!value.isDouble())
			return false;
		target = value.toDouble();
		return true;
	};
	if (!readOptionalDouble(QStringLiteral("healthPercent"), parsed.battery.healthPercent)
		|| !readOptionalDouble(QStringLiteral("powerWatts"), parsed.battery.powerWatts)
		|| !readOptionalDouble(QStringLiteral("temperatureCelsius"), parsed.battery.temperatureCelsius))
		return false;

	const QJsonValue remaining = battery.value(QStringLiteral("remainingMinutes"));
	if (remaining.isNull())
		parsed.battery.remainingMinutes.reset();
	else if (remaining.isDouble())
		parsed.battery.remainingMinutes = remaining.toInt();
	else
		return false;

	for (const QJsonValue& value : json.value(QStringLiteral("availableProfiles")).toArray()) {
		if (!value.isString())
			return false;
		const auto profile = powerProfileFromName(value.toString());
		if (!profile)
			return false;
		parsed.availableProfiles.append(*profile);
	}

	const QJsonValue current = json.value(QStringLiteral("currentProfile"));
	if (current.isNull())
		parsed.currentProfile.reset();
	else if (current.isString()) {
		parsed.currentProfile = powerProfileFromName(current.toString());
		if (!parsed.currentProfile)
			return false;
	}
	else
		return false;

	snapshot = std::move(parsed);
	return true;
}
