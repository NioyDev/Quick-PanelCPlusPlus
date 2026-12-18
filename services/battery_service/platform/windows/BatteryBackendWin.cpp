#include "BatteryBackendWin.h"

#include "WinSystemBattery.h"

#include <QtConcurrent/QtConcurrentRun>
#include <QMutexLocker>

std::unique_ptr<IBatteryBackend> createPlatformBatteryBackend()
{
	return std::make_unique<BatteryBackendWin>();
}

BatteryBackendWin::BatteryBackendWin()
	: m_backend(std::make_unique<WinSystemBattery>())
{}

void BatteryBackendWin::readSnapshot(SnapshotCallback callback)
{
	QtConcurrent::run([this, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		callback(readSnapshotSync());
	});
}

void BatteryBackendWin::setProfile(PowerProfile profile, OperationCallback callback)
{
	QtConcurrent::run([this, profile, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		BatteryOperationResult result;
		result.success = m_backend->setProfile(profile);
		result.snapshot = readSnapshotSync();
		if (!result.success) {
			result.errorCode = QStringLiteral("OperationFailed");
			result.message = QStringLiteral("Windows did not apply the requested power profile");
		}
		callback(std::move(result));
	});
}

BatterySnapshot BatteryBackendWin::readSnapshotSync()
{
	BatterySnapshot snapshot;
	snapshot.battery = m_backend->readBattery();
	snapshot.availableProfiles = m_backend->availableProfiles();
	snapshot.currentProfile = m_backend->currentProfile();
	snapshot.available = snapshot.battery.present;
	if (!snapshot.available)
		snapshot.reason = QStringLiteral("No system battery is available");
	return snapshot;
}
