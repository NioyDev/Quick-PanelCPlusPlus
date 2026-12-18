#pragma once

#include "IBatteryBackend.h"

class BatteryBackendLinux final : public IBatteryBackend {
public:
	void readSnapshot(SnapshotCallback callback) override;
	void setProfile(PowerProfile profile, OperationCallback callback) override;
};
