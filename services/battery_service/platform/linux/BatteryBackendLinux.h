#pragma once

#include "IBatteryBackend.h"

#include <QMutex>
#include <QThreadPool>

class BatteryBackendLinux final : public IBatteryBackend {
public:
	BatteryBackendLinux();
	~BatteryBackendLinux() override;
	void readSnapshot(SnapshotCallback callback) override;
	void setProfile(PowerProfile profile, OperationCallback callback) override;

private:
	BatterySnapshot readSnapshotSync() const;
	QMutex m_mutex;
	QThreadPool m_threadPool;
};
