#pragma once

#include "IDisplayBrightnessBackend.h"

#include <QMutex>
#include <QThreadPool>

#include <memory>

class WinSystemDisplayBrightness;

class DisplayBrightnessBackendWin final : public IDisplayBrightnessBackend {
public:
	DisplayBrightnessBackendWin();
	~DisplayBrightnessBackendWin() override;
	void readSnapshot(SnapshotCallback callback) override;
	void setBrightnessPercent(int percent, OperationCallback callback) override;

private:
	DisplayBrightnessSnapshot readSnapshotSync();
	std::unique_ptr<WinSystemDisplayBrightness> m_backend;
	QMutex m_mutex;
	QThreadPool m_threadPool;
};
