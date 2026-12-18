#pragma once

#include "BatteryServiceProxy.h"

#include <QProcess>
#include <QTimer>

#include <memory>

class ServiceManager final : public QObject {
	Q_OBJECT

public:
	explicit ServiceManager(QObject* parent = nullptr);
	std::shared_ptr<BatteryServiceProxy> battery() const;
	void start();
	void shutdown();

signals:
	void serviceStateChanged(ServiceState state, const QString& reason);

private slots:
	void startBatteryService();
	void connectBatteryClient();
	void scheduleRestart(const QString& reason);
	void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
	void setState(ServiceState state, const QString& reason = {});
	QString batteryServicePath() const;

	std::shared_ptr<BatteryServiceProxy> m_batteryProxy;
	QProcess m_batteryProcess;
	QTimer m_retryTimer;
	QTimer m_connectTimeout;
	QTimer m_stabilityTimer;
	QString m_pipeName;
	int m_restartAttempts = 0;
	int m_connectAttempts = 0;
	bool m_started = false;
	bool m_restartScheduled = false;
	bool m_stopping = false;
};
