#pragma once

#include "IDisplayBrightnessBackend.h"

#include <QMutex>
#include <QStringList>
#include <QThreadPool>

class DisplayBrightnessBackendLinux final : public IDisplayBrightnessBackend {
public:
	DisplayBrightnessBackendLinux();
	~DisplayBrightnessBackendLinux() override;
	void readSnapshot(SnapshotCallback callback) override;
	void setBrightnessPercent(int percent, OperationCallback callback) override;

private:
	DisplayBrightnessSnapshot readSnapshotSync() const;
	QStringList backlightDevices() const;
	QMutex m_mutex;
	QThreadPool m_threadPool;
};
