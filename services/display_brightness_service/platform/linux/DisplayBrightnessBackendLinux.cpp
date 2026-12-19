#include "DisplayBrightnessBackendLinux.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

Q_LOGGING_CATEGORY(displayBrightnessLinuxLog, "quickpanel.display_brightness.linux")

std::unique_ptr<IDisplayBrightnessBackend> createPlatformDisplayBrightnessBackend()
{
	return std::make_unique<DisplayBrightnessBackendLinux>();
}

DisplayBrightnessBackendLinux::DisplayBrightnessBackendLinux()
{
	m_threadPool.setMaxThreadCount(1);
}

DisplayBrightnessBackendLinux::~DisplayBrightnessBackendLinux()
{
	m_threadPool.waitForDone();
}

QStringList DisplayBrightnessBackendLinux::backlightDevices() const
{
	const QDir root(QStringLiteral("/sys/class/backlight"));
	const QStringList entries = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	QStringList devices;
	for (const QString& entry : entries) {
		const QString path = root.filePath(entry);
		if (QFileInfo::exists(QDir(path).filePath(QStringLiteral("brightness")))
			&& QFileInfo::exists(QDir(path).filePath(QStringLiteral("max_brightness"))))
			devices.append(path);
	}
	return devices;
}

DisplayBrightnessSnapshot DisplayBrightnessBackendLinux::readSnapshotSync() const
{
	DisplayBrightnessSnapshot snapshot;
	const QStringList devices = backlightDevices();
	if (devices.isEmpty()) {
		snapshot.reason = QStringLiteral("No Linux backlight device is available under /sys/class/backlight");
		return snapshot;
	}

	for (const QString& device : devices) {
		QFile currentFile(QDir(device).filePath(QStringLiteral("brightness")));
		QFile maximumFile(QDir(device).filePath(QStringLiteral("max_brightness")));
		if (!currentFile.open(QIODevice::ReadOnly | QIODevice::Text)
			|| !maximumFile.open(QIODevice::ReadOnly | QIODevice::Text))
			continue;

		bool currentOk = false;
		bool maximumOk = false;
		const qlonglong current = QString::fromUtf8(currentFile.readAll()).trimmed().toLongLong(&currentOk);
		const qlonglong maximum = QString::fromUtf8(maximumFile.readAll()).trimmed().toLongLong(&maximumOk);
		if (!currentOk || !maximumOk || maximum <= 0 || current < 0)
			continue;

		snapshot.available = true;
		snapshot.percent = std::clamp(static_cast<int>((current * 100 + maximum / 2) / maximum), 0, 100);
		return snapshot;
	}

	snapshot.reason = QStringLiteral("Linux backlight devices could not be read");
	return snapshot;
}

void DisplayBrightnessBackendLinux::readSnapshot(SnapshotCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		callback(readSnapshotSync());
	});
}

void DisplayBrightnessBackendLinux::setBrightnessPercent(int percent, OperationCallback callback)
{
	QtConcurrent::run(&m_threadPool, [this, percent = std::clamp(percent, 0, 100),
		callback = std::move(callback)]() mutable {
		QMutexLocker lock(&m_mutex);
		DisplayBrightnessOperationResult result;
		const QStringList devices = backlightDevices();
		bool applied = false;
		QString failureReason;
		for (const QString& device : devices) {
			QFile maximumFile(QDir(device).filePath(QStringLiteral("max_brightness")));
			if (!maximumFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
				failureReason = QStringLiteral("Cannot read maximum brightness for %1").arg(device);
				continue;
			}
			bool maximumOk = false;
			const qlonglong maximum = QString::fromUtf8(maximumFile.readAll()).trimmed().toLongLong(&maximumOk);
			if (!maximumOk || maximum <= 0) {
				failureReason = QStringLiteral("Invalid maximum brightness for %1").arg(device);
				continue;
			}

			QFile currentFile(QDir(device).filePath(QStringLiteral("brightness")));
			if (!currentFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
				failureReason = QStringLiteral("Permission denied writing %1").arg(currentFile.fileName());
				continue;
			}
			const qlonglong value = (maximum * percent + 50) / 100;
			if (currentFile.write(QByteArray::number(value)) == -1) {
				failureReason = currentFile.errorString();
				continue;
			}
			applied = true;
		}

		result.success = applied;
		result.snapshot = readSnapshotSync();
		if (!applied) {
			result.errorCode = devices.isEmpty() ? QStringLiteral("Unavailable") : QStringLiteral("OperationFailed");
			result.message = failureReason.isEmpty()
				? QStringLiteral("No Linux backlight device could be updated") : failureReason;
			qCWarning(displayBrightnessLinuxLog) << result.message;
		}
		callback(std::move(result));
	});
}
