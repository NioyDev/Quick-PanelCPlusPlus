#pragma once

#include "BatteryServiceProxy.h"
#include "BluetoothServiceProxy.h"
#include "ControlServiceProxy.h"
#include "DateTimeSettingsServiceProxy.h"
#include "DisplayBrightnessServiceProxy.h"
#include "SystemKeyServiceProxy.h"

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
	std::shared_ptr<ControlServiceProxy> control() const;
	std::shared_ptr<DateTimeSettingsServiceProxy> dateTimeSettings() const;
	std::shared_ptr<SystemKeyServiceProxy> systemKey() const;
	void start();
	void shutdown();

signals:
	void serviceStateChanged(ServiceState state, const QString& reason);
	void bluetoothStateChanged(ServiceState state, const QString& reason);
	void displayBrightnessStateChanged(ServiceState state, const QString& reason);
	void controlStateChanged(ServiceState state, const QString& reason);
	void dateTimeSettingsStateChanged(ServiceState state, const QString& reason);
	void systemKeyStateChanged(ServiceState state, const QString& reason);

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
	void startControlService();
	void connectControlClient();
	void scheduleControlRestart(const QString& reason);
	void handleControlProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
	void startDateTimeSettingsService();
	void connectDateTimeSettingsClient();
	void scheduleDateTimeSettingsRestart(const QString& reason);
	void handleDateTimeSettingsProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
	void startSystemKeyService();
	void connectSystemKeyClient();
	void scheduleSystemKeyRestart(const QString& reason);
	void handleSystemKeyProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
	void setState(ServiceState state, const QString& reason = {});
	void setBluetoothState(ServiceState state, const QString& reason = {});
	void setDisplayBrightnessState(ServiceState state, const QString& reason = {});
	void setControlState(ServiceState state, const QString& reason = {});
	void setDateTimeSettingsState(ServiceState state, const QString& reason = {});
	void setSystemKeyState(ServiceState state, const QString& reason = {});
	QString batteryServicePath() const;
	QString bluetoothServicePath() const;
	QString displayBrightnessServicePath() const;
	QString controlServicePath() const;
	QString dateTimeSettingsServicePath() const;
	QString systemKeyServicePath() const;

	std::shared_ptr<BatteryServiceProxy> m_batteryProxy;
	std::shared_ptr<BluetoothServiceProxy> m_bluetoothProxy;
	std::shared_ptr<DisplayBrightnessServiceProxy> m_displayBrightnessProxy;
	std::shared_ptr<ControlServiceProxy> m_controlProxy;
	std::shared_ptr<DateTimeSettingsServiceProxy> m_dateTimeSettingsProxy;
	std::shared_ptr<SystemKeyServiceProxy> m_systemKeyProxy;
	QProcess m_batteryProcess;
	QProcess m_bluetoothProcess;
	QProcess m_displayBrightnessProcess;
	QProcess m_controlProcess;
	QProcess m_dateTimeSettingsProcess;
	QProcess m_systemKeyProcess;
	QTimer m_retryTimer;
	QTimer m_connectTimeout;
	QTimer m_stabilityTimer;
	QTimer m_bluetoothRetryTimer;
	QTimer m_bluetoothConnectTimeout;
	QTimer m_bluetoothStabilityTimer;
	QTimer m_displayBrightnessRetryTimer;
	QTimer m_displayBrightnessConnectTimeout;
	QTimer m_displayBrightnessStabilityTimer;
	QTimer m_controlRetryTimer;
	QTimer m_controlConnectTimeout;
	QTimer m_controlStabilityTimer;
	QTimer m_dateTimeSettingsRetryTimer;
	QTimer m_dateTimeSettingsConnectTimeout;
	QTimer m_dateTimeSettingsStabilityTimer;
	QTimer m_systemKeyRetryTimer;
	QTimer m_systemKeyConnectTimeout;
	QTimer m_systemKeyStabilityTimer;
	QString m_pipeName;
	QString m_bluetoothPipeName;
	QString m_displayBrightnessPipeName;
	QString m_controlPipeName;
	QString m_dateTimeSettingsPipeName;
	QString m_systemKeyPipeName;
	int m_restartAttempts = 0;
	int m_connectAttempts = 0;
	int m_bluetoothRestartAttempts = 0;
	int m_bluetoothConnectAttempts = 0;
	int m_displayBrightnessRestartAttempts = 0;
	int m_displayBrightnessConnectAttempts = 0;
	int m_controlRestartAttempts = 0;
	int m_controlConnectAttempts = 0;
	int m_dateTimeSettingsRestartAttempts = 0;
	int m_dateTimeSettingsConnectAttempts = 0;
	int m_systemKeyRestartAttempts = 0;
	int m_systemKeyConnectAttempts = 0;
	bool m_started = false;
	bool m_restartScheduled = false;
	bool m_bluetoothRestartScheduled = false;
	bool m_displayBrightnessRestartScheduled = false;
	bool m_controlRestartScheduled = false;
	bool m_dateTimeSettingsRestartScheduled = false;
	bool m_systemKeyRestartScheduled = false;
	bool m_stopping = false;
};
