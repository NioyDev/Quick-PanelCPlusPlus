#pragma once

#include "BatteryServiceProxy.h"
#include "BluetoothServiceProxy.h"
#include "DisplayBrightnessServiceProxy.h"

#include <QProcess>
#include <QTimer>

#include <memory>

class ServiceManager final : public QObject {
	Q_OBJECT

public:
	explicit ServiceManager(QObject* parent = nullptr);
	std::shared_ptr<BatteryServiceProxy> battery() const;
	std::shared_ptr<BluetoothServiceProxy> bluetooth() const;
	std::shared_ptr<DisplayBrightnessServiceProxy> displayBrightness() const;
	void start();
	void shutdown();

signals:
	void serviceStateChanged(ServiceState state, const QString& reason);
	void bluetoothStateChanged(ServiceState state, const QString& reason);
	void displayBrightnessStateChanged(ServiceState state, const QString& reason);

private slots:
	void startBatteryService();
	void connectBatteryClient();
	void scheduleRestart(const QString& reason);
	void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
	void startBluetoothService();
	void connectBluetoothClient();
	void scheduleBluetoothRestart(const QString& reason);
	void handleBluetoothProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
	void startDisplayBrightnessService();
	void connectDisplayBrightnessClient();
	void scheduleDisplayBrightnessRestart(const QString& reason);
	void handleDisplayBrightnessProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
	void setState(ServiceState state, const QString& reason = {});
	void setBluetoothState(ServiceState state, const QString& reason = {});
	void setDisplayBrightnessState(ServiceState state, const QString& reason = {});
	QString batteryServicePath() const;
	QString bluetoothServicePath() const;
	QString displayBrightnessServicePath() const;

	std::shared_ptr<BatteryServiceProxy> m_batteryProxy;
	std::shared_ptr<BluetoothServiceProxy> m_bluetoothProxy;
	std::shared_ptr<DisplayBrightnessServiceProxy> m_displayBrightnessProxy;
	QProcess m_batteryProcess;
	QProcess m_bluetoothProcess;
	QProcess m_displayBrightnessProcess;
	QTimer m_retryTimer;
	QTimer m_connectTimeout;
	QTimer m_stabilityTimer;
	QTimer m_bluetoothRetryTimer;
	QTimer m_bluetoothConnectTimeout;
	QTimer m_bluetoothStabilityTimer;
	QTimer m_displayBrightnessRetryTimer;
	QTimer m_displayBrightnessConnectTimeout;
	QTimer m_displayBrightnessStabilityTimer;
	QString m_pipeName;
	QString m_bluetoothPipeName;
	QString m_displayBrightnessPipeName;
	int m_restartAttempts = 0;
	int m_connectAttempts = 0;
	int m_bluetoothRestartAttempts = 0;
	int m_bluetoothConnectAttempts = 0;
	int m_displayBrightnessRestartAttempts = 0;
	int m_displayBrightnessConnectAttempts = 0;
	bool m_started = false;
	bool m_restartScheduled = false;
	bool m_bluetoothRestartScheduled = false;
	bool m_displayBrightnessRestartScheduled = false;
	bool m_stopping = false;
};
