#include "BatteryBackendLinux.h"

#include <QtConcurrent/QtConcurrentRun>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

#ifdef QUICKPANEL_HAS_QTDBUS
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QVariant>

namespace {
constexpr auto kUPowerService = "org.freedesktop.UPower";
constexpr auto kUPowerRoot = "/org/freedesktop/UPower";
constexpr auto kUPowerInterface = "org.freedesktop.UPower";
constexpr auto kDeviceInterface = "org.freedesktop.UPower.Device";
constexpr auto kPowerProfilesService = "net.hadess.PowerProfiles";
constexpr auto kPowerProfilesPath = "/net/hadess/PowerProfiles";
constexpr auto kPowerProfilesInterface = "net.hadess.PowerProfiles";
constexpr auto kPropertiesInterface = "org.freedesktop.DBus.Properties";

std::optional<QVariant> readProperty(const QDBusConnection& connection, const QString& service,
	const QString& path, const QString& interfaceName, const QString& propertyName)
{
	QDBusInterface properties(service, path, QString::fromLatin1(kPropertiesInterface), connection);
	if (!properties.isValid())
		return std::nullopt;
	const QDBusReply<QDBusVariant> reply = properties.call(QStringLiteral("Get"),
		interfaceName, propertyName);
	if (!reply.isValid())
		return std::nullopt;
	return reply.value().variant();
}

QList<PowerProfile> availableProfiles(const QDBusConnection& connection)
{
	const auto property = readProperty(connection, QString::fromLatin1(kPowerProfilesService),
		QString::fromLatin1(kPowerProfilesPath), QString::fromLatin1(kPowerProfilesInterface),
		QStringLiteral("Profiles"));
	if (!property || !property->canConvert<QDBusArgument>())
		return {};

	QDBusArgument entries = property->value<QDBusArgument>();
	QList<PowerProfile> profiles;
	entries.beginArray();
	while (!entries.atEnd()) {
		QString name;
		QString driver;
		QString platformProfile;
		QString degradedReason;
		entries.beginStructure();
		entries >> name >> driver >> platformProfile >> degradedReason;
		entries.endStructure();
		if (name == QLatin1String("power-saver"))
			profiles.append(PowerProfile::PowerSaver);
		else if (name == QLatin1String("balanced"))
			profiles.append(PowerProfile::Balanced);
		else if (name == QLatin1String("performance"))
			profiles.append(PowerProfile::Performance);
	}
	entries.endArray();
	return profiles;
}

std::optional<PowerProfile> currentProfile(const QDBusConnection& connection)
{
	const auto value = readProperty(connection, QString::fromLatin1(kPowerProfilesService),
		QString::fromLatin1(kPowerProfilesPath), QString::fromLatin1(kPowerProfilesInterface),
		QStringLiteral("ActiveProfile"));
	if (!value)
		return std::nullopt;
	const QString profile = value->toString();
	if (profile == QLatin1String("power-saver"))
		return PowerProfile::PowerSaver;
	if (profile == QLatin1String("balanced"))
		return PowerProfile::Balanced;
	if (profile == QLatin1String("performance"))
		return PowerProfile::Performance;
	return std::nullopt;
}

bool setCurrentProfile(const QDBusConnection& connection, PowerProfile profile)
{
	QString name;
	switch (profile) {
	case PowerProfile::PowerSaver: name = QStringLiteral("power-saver"); break;
	case PowerProfile::Balanced: name = QStringLiteral("balanced"); break;
	case PowerProfile::Performance: name = QStringLiteral("performance"); break;
	}
	QDBusInterface properties(QString::fromLatin1(kPowerProfilesService),
		QString::fromLatin1(kPowerProfilesPath), QString::fromLatin1(kPropertiesInterface), connection);
	if (!properties.isValid() || !availableProfiles(connection).contains(profile))
		return false;
	const QDBusMessage reply = properties.call(QStringLiteral("Set"),
		QString::fromLatin1(kPowerProfilesInterface), QStringLiteral("ActiveProfile"),
		QVariant::fromValue(QDBusVariant(name)));
	return reply.type() != QDBusMessage::ErrorMessage;
}

std::optional<QVariant> deviceProperty(const QDBusConnection& connection,
	const QString& path, const QString& name)
{
	return readProperty(connection, QString::fromLatin1(kUPowerService), path,
		QString::fromLatin1(kDeviceInterface), name);
}

std::optional<double> deviceNumber(const QDBusConnection& connection,
	const QString& path, const QString& name)
{
	const auto value = deviceProperty(connection, path, name);
	if (!value)
		return std::nullopt;
	bool ok = false;
	const double number = value->toDouble(&ok);
	return ok ? std::optional<double>(number) : std::nullopt;
}
}
#endif

std::unique_ptr<IBatteryBackend> createPlatformBatteryBackend()
{
	return std::make_unique<BatteryBackendLinux>();
}

BatteryBackendLinux::BatteryBackendLinux()
{
	m_threadPool.setMaxThreadCount(1);
}

BatteryBackendLinux::~BatteryBackendLinux()
{
	m_threadPool.waitForDone();
}

void BatteryBackendLinux::readSnapshot(SnapshotCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		callback(readSnapshotSync());
	});
}

void BatteryBackendLinux::setProfile(PowerProfile profile, OperationCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, profile, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		BatteryOperationResult result;
#ifdef QUICKPANEL_HAS_QTDBUS
		const QDBusConnection connection = QDBusConnection::systemBus();
		result.success = setCurrentProfile(connection, profile);
		result.snapshot = readSnapshotSync();
		if (!result.success) {
			result.errorCode = result.snapshot.availableProfiles.isEmpty()
				? QStringLiteral("Unavailable") : QStringLiteral("OperationFailed");
			result.message = QStringLiteral("power-profiles-daemon did not apply the requested profile");
		}
#else
		Q_UNUSED(profile);
		result.errorCode = QStringLiteral("Unavailable");
		result.message = QStringLiteral("QtDBus is not available in this build");
		result.snapshot.reason = result.message;
#endif
		callback(std::move(result));
	});
}

BatterySnapshot BatteryBackendLinux::readSnapshotSync() const
{
	BatterySnapshot snapshot;
#ifdef QUICKPANEL_HAS_QTDBUS
	const QDBusConnection connection = QDBusConnection::systemBus();
	const QString service = QString::fromLatin1(kUPowerService);
	QDBusInterface upower(service, QString::fromLatin1(kUPowerRoot),
		QString::fromLatin1(kUPowerInterface), connection);
	if (!upower.isValid()) {
		snapshot.reason = QStringLiteral("UPower is unavailable on the session/system bus");
	} else {
		const QDBusReply<QDBusObjectPath> displayPath = upower.call(QStringLiteral("GetDisplayDevice"));
		if (!displayPath.isValid()) {
			snapshot.reason = QStringLiteral("UPower could not provide its display battery device");
		} else {
			const QString path = displayPath.value().path();
			const auto present = deviceProperty(connection, path, QStringLiteral("IsPresent"));
			const auto percentage = deviceNumber(connection, path, QStringLiteral("Percentage"));
			if (present && present->toBool() && percentage) {
				snapshot.battery.present = true;
				snapshot.battery.capacityPercent = std::clamp(static_cast<int>(std::lround(*percentage)), 0, 100);
				const auto state = deviceProperty(connection, path, QStringLiteral("State"));
				if (state) {
					switch (state->toUInt()) {
					case 1: snapshot.battery.state = BatteryState::Charging; break;
					case 2: snapshot.battery.state = BatteryState::Discharging; break;
					case 4: snapshot.battery.state = BatteryState::Full; break;
					case 6: snapshot.battery.state = BatteryState::NotCharging; break;
					default: snapshot.battery.state = BatteryState::Unknown; break;
					}
				}
				const auto fullDesign = deviceNumber(connection, path, QStringLiteral("EnergyFullDesign"));
				const auto full = deviceNumber(connection, path, QStringLiteral("EnergyFull"));
				if (fullDesign && full && *fullDesign > 0)
					snapshot.battery.healthPercent = *full / *fullDesign * 100.0;
				snapshot.battery.powerWatts = deviceNumber(connection, path, QStringLiteral("EnergyRate"));
				snapshot.battery.temperatureCelsius = deviceNumber(connection, path, QStringLiteral("Temperature"));
				const auto remainingSeconds = snapshot.battery.state == BatteryState::Discharging
					? deviceNumber(connection, path, QStringLiteral("TimeToEmpty"))
					: deviceNumber(connection, path, QStringLiteral("TimeToFull"));
				if (remainingSeconds && *remainingSeconds > 0)
					snapshot.battery.remainingMinutes = static_cast<int>(*remainingSeconds / 60.0);
			} else {
				snapshot.reason = QStringLiteral("No system battery is available through UPower");
			}
		}
	}
	snapshot.availableProfiles = availableProfiles(connection);
	snapshot.currentProfile = currentProfile(connection);
	snapshot.available = snapshot.battery.present;
#else
	snapshot.reason = QStringLiteral("QtDBus is not available in this build");
#endif
	return snapshot;
}
