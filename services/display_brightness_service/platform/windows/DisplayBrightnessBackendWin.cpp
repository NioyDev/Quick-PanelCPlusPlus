#include "DisplayBrightnessBackendWin.h"

#include "WinSystemDisplayBrightness.h"

#include <QtConcurrent/QtConcurrentRun>
#include <QMutexLocker>

#include <algorithm>

std::unique_ptr<IDisplayBrightnessBackend> createPlatformDisplayBrightnessBackend()
{
	return std::make_unique<DisplayBrightnessBackendWin>();
}

DisplayBrightnessBackendWin::DisplayBrightnessBackendWin()
	: m_backend(std::make_unique<WinSystemDisplayBrightness>())
{
	m_threadPool.setMaxThreadCount(1);
}

DisplayBrightnessBackendWin::~DisplayBrightnessBackendWin()
{
	m_threadPool.waitForDone();
}

void DisplayBrightnessBackendWin::readSnapshot(SnapshotCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		callback(readSnapshotSync());
	});
}

void DisplayBrightnessBackendWin::setBrightnessPercent(int percent, OperationCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, percent = std::clamp(percent, 0, 100),
		callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		DisplayBrightnessOperationResult result;
		result.success = m_backend->setBrightnessPercent(percent);
		result.snapshot = readSnapshotSync();
		if (!result.success) {
			result.errorCode = result.snapshot.available
				? QStringLiteral("OperationFailed") : QStringLiteral("Unavailable");
			result.message = result.snapshot.available
				? QStringLiteral("Windows did not apply the requested brightness")
				: result.snapshot.reason;
		}
		callback(std::move(result));
	});
}

DisplayBrightnessSnapshot DisplayBrightnessBackendWin::readSnapshotSync()
{
	DisplayBrightnessSnapshot snapshot;
	const std::optional<int> percent = m_backend->brightnessPercent();
	snapshot.available = percent.has_value();
	if (percent)
		snapshot.percent = std::clamp(*percent, 0, 100);
	else
		snapshot.reason = QStringLiteral("No controllable display brightness is available");
	return snapshot;
}
