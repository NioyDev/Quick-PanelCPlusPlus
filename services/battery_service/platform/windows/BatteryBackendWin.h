#pragma once

#include "IBatteryBackend.h"

#include <QMutex>
#include <QThreadPool>

#include <memory>

class WinSystemBattery;

class BatteryBackendWin final : public IBatteryBackend {
public:
	BatteryBackendWin();
	~BatteryBackendWin() override;
	void readSnapshot(SnapshotCallback callback) override;
	void setProfile(PowerProfile profile, OperationCallback callback) override;

private:
	BatterySnapshot readSnapshotSync();
	std::unique_ptr<WinSystemBattery> m_backend;
	QMutex m_mutex;
	QThreadPool m_threadPool;
};
