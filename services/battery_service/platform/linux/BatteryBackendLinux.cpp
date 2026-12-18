#include "BatteryBackendLinux.h"

std::unique_ptr<IBatteryBackend> createPlatformBatteryBackend()
{
	return std::make_unique<BatteryBackendLinux>();
}

void BatteryBackendLinux::readSnapshot(SnapshotCallback callback)
{
	BatterySnapshot snapshot;
	snapshot.available = false;
	snapshot.reason = QStringLiteral("Linux battery backend is not implemented yet");
	callback(std::move(snapshot));
}

void BatteryBackendLinux::setProfile(PowerProfile, OperationCallback callback)
{
	BatteryOperationResult result;
	result.errorCode = QStringLiteral("Unavailable");
	result.message = QStringLiteral("Linux battery backend is not implemented yet");
	result.snapshot.available = false;
	result.snapshot.reason = result.message;
	callback(std::move(result));
}
