#pragma once

#include "DisplayBrightnessTypes.h"

#include <functional>
#include <memory>

#include <QString>

struct DisplayBrightnessOperationResult {
	bool success = false;
	DisplayBrightnessSnapshot snapshot;
	QString errorCode;
	QString message;
};

class IDisplayBrightnessBackend {
public:
	using SnapshotCallback = std::function<void(DisplayBrightnessSnapshot)>;
	using OperationCallback = std::function<void(DisplayBrightnessOperationResult)>;

	virtual ~IDisplayBrightnessBackend() = default;
	virtual void readSnapshot(SnapshotCallback callback) = 0;
	virtual void setBrightnessPercent(int percent, OperationCallback callback) = 0;
};

std::unique_ptr<IDisplayBrightnessBackend> createPlatformDisplayBrightnessBackend();
