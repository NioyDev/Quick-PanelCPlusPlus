#pragma once

#include "BatteryTypes.h"

#include <functional>
#include <memory>

struct BatteryOperationResult {
	bool success = false;
	BatterySnapshot snapshot;
	QString errorCode;
	QString message;
};

class IBatteryBackend {
public:
	using SnapshotCallback = std::function<void(BatterySnapshot)>;
	using OperationCallback = std::function<void(BatteryOperationResult)>;

	virtual ~IBatteryBackend() = default;
	virtual void readSnapshot(SnapshotCallback callback) = 0;
	virtual void setProfile(PowerProfile profile, OperationCallback callback) = 0;
};

std::unique_ptr<IBatteryBackend> createPlatformBatteryBackend();
