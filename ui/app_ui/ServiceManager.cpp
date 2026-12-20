#include "ServiceManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QLoggingCategory>
#include <QTimer>

Q_LOGGING_CATEGORY(serviceManagerLog, "quickpanel.ui.services")

ServiceManager::ServiceManager(QObject* parent)
	: QObject(parent)
	, m_batteryProxy(std::make_shared<BatteryServiceProxy>())
	, m_bluetoothProxy(std::make_shared<BluetoothServiceProxy>())
	, m_displayBrightnessProxy(std::make_shared<DisplayBrightnessServiceProxy>())
	, m_controlProxy(std::make_shared<ControlServiceProxy>())
	, m_dateTimeSettingsProxy(std::make_shared<DateTimeSettingsServiceProxy>())
	, m_systemKeyProxy(std::make_shared<SystemKeyServiceProxy>())
	, m_pipeName(QStringLiteral("quickpanel_battery"))
	, m_bluetoothPipeName(QStringLiteral("quickpanel_bluetooth"))
	, m_displayBrightnessPipeName(QStringLiteral("quickpanel_display_brightness"))
	, m_controlPipeName(QStringLiteral("quickpanel_control"))
	, m_dateTimeSettingsPipeName(QStringLiteral("quickpanel_date_time_settings"))
	, m_systemKeyPipeName(QStringLiteral("quickpanel_system_key"))
{
	m_batteryProcess.setProgram(batteryServicePath());
	m_batteryProcess.setArguments({QStringLiteral("--pipe"), m_pipeName});
	connect(&m_batteryProcess, &QProcess::started,
		this, [this] { m_connectAttempts = 0; connectBatteryClient(); });
	connect(&m_batteryProcess, &QProcess::finished,
		this, &ServiceManager::handleProcessFinished);
	connect(&m_batteryProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (m_stopping)
			return;
		if (error == QProcess::FailedToStart)
			scheduleRestart(m_batteryProcess.errorString());
	});
	connect(m_batteryProxy.get(), &BatteryServiceProxy::ready, this, [this] {
		m_connectTimeout.stop();
		m_retryTimer.stop();
		m_restartScheduled = false;
		m_stabilityTimer.start(30000);
		setState(ServiceState::Connected);
	});
	connect(m_batteryProxy.get(), &BatteryServiceProxy::connectionError, this, [this](const QString& reason) {
		if (!m_stopping && m_batteryProcess.state() == QProcess::Running) {
			m_batteryProxy->disconnectFromServer();
			m_retryTimer.start(100);
		}
		qCWarning(serviceManagerLog) << "Battery IPC connection issue:" << reason;
	});
	connect(m_batteryProxy.get(), &BatteryServiceProxy::operationError, this,
		[](const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "Battery operation failed:" << code << message;
		});
	connect(m_batteryProxy.get(), &ISystemBattery::availabilityChanged, this,
		[this](bool available, const QString& reason) {
			emit serviceStateChanged(available ? ServiceState::Connected : ServiceState::Unavailable, reason);
		});
	connect(m_batteryProxy.get(), &BatteryServiceProxy::disconnected, this, [this] {
		if (m_stopping || !m_started || m_batteryProcess.state() != QProcess::Running)
			return;
		scheduleRestart(QStringLiteral("Battery service IPC connection was lost"));
	});

	m_retryTimer.setSingleShot(true);
	connect(&m_retryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_restartAttempts > 3)
			return;
		if (m_restartScheduled && m_batteryProcess.state() != QProcess::NotRunning) {
			m_retryTimer.start(100);
			return;
		}
		if (m_batteryProcess.state() == QProcess::NotRunning)
			startBatteryService();
		else
			connectBatteryClient();
	});

	m_connectTimeout.setSingleShot(true);
	m_connectTimeout.setInterval(5000);
	m_stabilityTimer.setSingleShot(true);
	connect(&m_stabilityTimer, &QTimer::timeout, this, [this] {
		m_restartAttempts = 0;
	});
	connect(&m_connectTimeout, &QTimer::timeout, this, [this] {
		if (!m_batteryProxy->isConnected() && !m_stopping) {
			m_batteryProcess.kill();
			scheduleRestart(QStringLiteral("Battery service did not become ready within 5 seconds"));
		}
	});

	m_bluetoothProcess.setProgram(bluetoothServicePath());
	m_bluetoothProcess.setArguments({QStringLiteral("--pipe"), m_bluetoothPipeName});
	connect(&m_bluetoothProcess, &QProcess::started,
		this, [this] { m_bluetoothConnectAttempts = 0; connectBluetoothClient(); });
	connect(&m_bluetoothProcess, &QProcess::finished,
		this, &ServiceManager::handleBluetoothProcessFinished);
	connect(&m_bluetoothProcess, &QProcess::errorOccurred, this,
		[this](QProcess::ProcessError error) {
			if (!m_stopping && error == QProcess::FailedToStart)
				scheduleBluetoothRestart(m_bluetoothProcess.errorString());
		});
	connect(m_bluetoothProxy.get(), &BluetoothServiceProxy::ready, this, [this] {
		m_bluetoothConnectTimeout.stop();
		m_bluetoothRetryTimer.stop();
		m_bluetoothRestartScheduled = false;
		m_bluetoothStabilityTimer.start(30000);
		setBluetoothState(ServiceState::Connected);
	});
	connect(m_bluetoothProxy.get(), &BluetoothServiceProxy::connectionError,
		this, [this](const QString& reason) {
			if (!m_stopping && m_bluetoothProcess.state() == QProcess::Running) {
				m_bluetoothProxy->disconnectFromServer();
				m_bluetoothRetryTimer.start(100);
			}
			qCWarning(serviceManagerLog) << "Bluetooth IPC connection issue:" << reason;
		});
	connect(m_bluetoothProxy.get(), &BluetoothServiceProxy::operationError, this,
		[](const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "Bluetooth operation failed:" << code << message;
		});
	connect(m_bluetoothProxy.get(), &BluetoothServiceProxy::availabilityChanged,
		this, [this](bool available, const QString& reason) {
			setBluetoothState(available ? ServiceState::Connected : ServiceState::Unavailable, reason);
		});
	connect(m_bluetoothProxy.get(), &BluetoothServiceProxy::disconnected, this, [this] {
			if (m_stopping || !m_started || m_bluetoothProcess.state() != QProcess::Running)
				return;
			scheduleBluetoothRestart(QStringLiteral("Bluetooth service IPC connection was lost"));
	});

	m_bluetoothRetryTimer.setSingleShot(true);
	connect(&m_bluetoothRetryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_bluetoothRestartAttempts > 3)
			return;
		if (m_bluetoothRestartScheduled && m_bluetoothProcess.state() != QProcess::NotRunning) {
			m_bluetoothRetryTimer.start(100);
			return;
		}
		if (m_bluetoothProcess.state() == QProcess::NotRunning)
			startBluetoothService();
		else
			connectBluetoothClient();
	});
	m_bluetoothConnectTimeout.setSingleShot(true);
	m_bluetoothConnectTimeout.setInterval(5000);
	m_bluetoothStabilityTimer.setSingleShot(true);
	connect(&m_bluetoothStabilityTimer, &QTimer::timeout, this, [this] {
		m_bluetoothRestartAttempts = 0;
	});
	connect(&m_bluetoothConnectTimeout, &QTimer::timeout, this, [this] {
		if (!m_bluetoothProxy->isConnected() && !m_stopping) {
			m_bluetoothProcess.kill();
			scheduleBluetoothRestart(QStringLiteral("Bluetooth service did not become ready within 5 seconds"));
		}
	});

	m_displayBrightnessProcess.setProgram(displayBrightnessServicePath());
	m_displayBrightnessProcess.setArguments({QStringLiteral("--pipe"), m_displayBrightnessPipeName});
	connect(&m_displayBrightnessProcess, &QProcess::started,
		this, [this] { m_displayBrightnessConnectAttempts = 0; connectDisplayBrightnessClient(); });
	connect(&m_displayBrightnessProcess, &QProcess::finished,
		this, &ServiceManager::handleDisplayBrightnessProcessFinished);
	connect(&m_displayBrightnessProcess, &QProcess::errorOccurred, this,
		[this](QProcess::ProcessError error) {
			if (!m_stopping && error == QProcess::FailedToStart)
				scheduleDisplayBrightnessRestart(m_displayBrightnessProcess.errorString());
		});
	connect(m_displayBrightnessProxy.get(), &DisplayBrightnessServiceProxy::ready, this, [this] {
		m_displayBrightnessConnectTimeout.stop();
		m_displayBrightnessRetryTimer.stop();
		m_displayBrightnessRestartScheduled = false;
		m_displayBrightnessStabilityTimer.start(30000);
		setDisplayBrightnessState(ServiceState::Connected);
	});
	connect(m_displayBrightnessProxy.get(), &DisplayBrightnessServiceProxy::connectionError,
		this, [this](const QString& reason) {
			if (!m_stopping && m_displayBrightnessProcess.state() == QProcess::Running) {
				m_displayBrightnessProxy->disconnectFromServer();
				m_displayBrightnessRetryTimer.start(100);
			}
			qCWarning(serviceManagerLog) << "Display brightness IPC connection issue:" << reason;
		});
	connect(m_displayBrightnessProxy.get(), &DisplayBrightnessServiceProxy::operationError,
		this, [](const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "Display brightness operation failed:" << code << message;
		});
	connect(m_displayBrightnessProxy.get(), &ISystemDisplayBrightness::availabilityChanged,
		this, [this](bool available, const QString& reason) {
			setDisplayBrightnessState(available ? ServiceState::Connected : ServiceState::Unavailable, reason);
		});
	connect(m_displayBrightnessProxy.get(), &DisplayBrightnessServiceProxy::disconnected, this, [this] {
			if (m_stopping || !m_started || m_displayBrightnessProcess.state() != QProcess::Running)
				return;
			scheduleDisplayBrightnessRestart(QStringLiteral("Display brightness service IPC connection was lost"));
		});

	m_displayBrightnessRetryTimer.setSingleShot(true);
	connect(&m_displayBrightnessRetryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_displayBrightnessRestartAttempts > 3)
			return;
		if (m_displayBrightnessRestartScheduled
			&& m_displayBrightnessProcess.state() != QProcess::NotRunning) {
			m_displayBrightnessRetryTimer.start(100);
			return;
		}
		if (m_displayBrightnessProcess.state() == QProcess::NotRunning)
			startDisplayBrightnessService();
		else
			connectDisplayBrightnessClient();
	});
	m_displayBrightnessConnectTimeout.setSingleShot(true);
	m_displayBrightnessConnectTimeout.setInterval(5000);
	m_displayBrightnessStabilityTimer.setSingleShot(true);
	connect(&m_displayBrightnessStabilityTimer, &QTimer::timeout, this, [this] {
		m_displayBrightnessRestartAttempts = 0;
	});
	connect(&m_displayBrightnessConnectTimeout, &QTimer::timeout, this, [this] {
		if (!m_displayBrightnessProxy->isConnected() && !m_stopping) {
			m_displayBrightnessProcess.kill();
			scheduleDisplayBrightnessRestart(
				QStringLiteral("Display brightness service did not become ready within 5 seconds"));
		}
	});

	m_controlProcess.setProgram(controlServicePath());
	m_controlProcess.setArguments({QStringLiteral("--pipe"), m_controlPipeName});
	connect(&m_controlProcess, &QProcess::started,
		this, [this] { m_controlConnectAttempts = 0; connectControlClient(); });
	connect(&m_controlProcess, &QProcess::finished,
		this, &ServiceManager::handleControlProcessFinished);
	connect(&m_controlProcess, &QProcess::errorOccurred, this,
		[this](QProcess::ProcessError error) {
			if (!m_stopping && error == QProcess::FailedToStart)
				scheduleControlRestart(m_controlProcess.errorString());
		});
	connect(m_controlProxy.get(), &ControlServiceProxy::ready, this, [this] {
		m_controlConnectTimeout.stop();
		m_controlRetryTimer.stop();
		m_controlRestartScheduled = false;
		m_controlStabilityTimer.start(30000);
		setControlState(ServiceState::Connected);
	});
	connect(m_controlProxy.get(), &ControlServiceProxy::connectionError,
		this, [this](const QString& reason) {
			if (!m_stopping && m_controlProcess.state() == QProcess::Running) {
				m_controlProxy->disconnectFromServer();
				m_controlRetryTimer.start(100);
			}
			qCWarning(serviceManagerLog) << "Control IPC connection issue:" << reason;
		});
	connect(m_controlProxy.get(), &ControlServiceProxy::operationError, this,
		[](const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "Control operation failed:" << code << message;
		});
	connect(m_controlProxy.get(), &ControlServiceProxy::availabilityChanged,
		this, [this](bool available, const QString& reason) {
			setControlState(available ? ServiceState::Connected : ServiceState::Unavailable, reason);
		});
	connect(m_controlProxy.get(), &ControlServiceProxy::disconnected, this, [this] {
			if (m_stopping || !m_started || m_controlProcess.state() != QProcess::Running)
				return;
			scheduleControlRestart(QStringLiteral("Control service IPC connection was lost"));
		});
	m_controlRetryTimer.setSingleShot(true);
	connect(&m_controlRetryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_controlRestartAttempts > 3)
			return;
		if (m_controlRestartScheduled && m_controlProcess.state() != QProcess::NotRunning) {
			m_controlRetryTimer.start(100);
			return;
		}
		if (m_controlProcess.state() == QProcess::NotRunning)
			startControlService();
		else
			connectControlClient();
	});
	m_controlConnectTimeout.setSingleShot(true);
	m_controlConnectTimeout.setInterval(5000);
	m_controlStabilityTimer.setSingleShot(true);
	connect(&m_controlStabilityTimer, &QTimer::timeout, this, [this] {
		m_controlRestartAttempts = 0;
	});
	connect(&m_controlConnectTimeout, &QTimer::timeout, this, [this] {
		if (!m_controlProxy->isConnected() && !m_stopping) {
			m_controlProcess.kill();
			scheduleControlRestart(QStringLiteral("Control service did not become ready within 5 seconds"));
		}
	});

	m_dateTimeSettingsProcess.setProgram(dateTimeSettingsServicePath());
	m_dateTimeSettingsProcess.setArguments({QStringLiteral("--pipe"), m_dateTimeSettingsPipeName});
	connect(&m_dateTimeSettingsProcess, &QProcess::started,
		this, [this] { m_dateTimeSettingsConnectAttempts = 0; connectDateTimeSettingsClient(); });
	connect(&m_dateTimeSettingsProcess, &QProcess::finished,
		this, &ServiceManager::handleDateTimeSettingsProcessFinished);
	connect(&m_dateTimeSettingsProcess, &QProcess::errorOccurred, this,
		[this](QProcess::ProcessError error) {
			if (!m_stopping && error == QProcess::FailedToStart)
				scheduleDateTimeSettingsRestart(m_dateTimeSettingsProcess.errorString());
		});
	connect(m_dateTimeSettingsProxy.get(), &DateTimeSettingsServiceProxy::ready, this, [this] {
		m_dateTimeSettingsConnectTimeout.stop();
		m_dateTimeSettingsRetryTimer.stop();
		m_dateTimeSettingsRestartScheduled = false;
		m_dateTimeSettingsStabilityTimer.start(30000);
		setDateTimeSettingsState(ServiceState::Connected);
	});
	connect(m_dateTimeSettingsProxy.get(), &DateTimeSettingsServiceProxy::connectionError,
		this, [this](const QString& reason) {
			if (!m_stopping && m_dateTimeSettingsProcess.state() == QProcess::Running) {
				m_dateTimeSettingsProxy->disconnectFromServer();
				m_dateTimeSettingsRetryTimer.start(100);
			}
			qCWarning(serviceManagerLog) << "Date/time settings IPC connection issue:" << reason;
		});
	connect(m_dateTimeSettingsProxy.get(), &DateTimeSettingsServiceProxy::serviceError, this,
		[](const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "Date/time settings operation failed:" << code << message;
		});
	connect(m_dateTimeSettingsProxy.get(), &DateTimeSettingsServiceProxy::disconnected, this, [this] {
		if (m_stopping || !m_started || m_dateTimeSettingsProcess.state() != QProcess::Running)
			return;
		scheduleDateTimeSettingsRestart(QStringLiteral("Date/time settings service IPC connection was lost"));
	});
	m_dateTimeSettingsRetryTimer.setSingleShot(true);
	connect(&m_dateTimeSettingsRetryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_dateTimeSettingsRestartAttempts > 3)
			return;
		if (m_dateTimeSettingsRestartScheduled
			&& m_dateTimeSettingsProcess.state() != QProcess::NotRunning) {
			m_dateTimeSettingsRetryTimer.start(100);
			return;
		}
		if (m_dateTimeSettingsProcess.state() == QProcess::NotRunning)
			startDateTimeSettingsService();
		else
			connectDateTimeSettingsClient();
	});
	m_dateTimeSettingsConnectTimeout.setSingleShot(true);
	m_dateTimeSettingsConnectTimeout.setInterval(5000);
	m_dateTimeSettingsStabilityTimer.setSingleShot(true);
	connect(&m_dateTimeSettingsStabilityTimer, &QTimer::timeout, this, [this] {
		m_dateTimeSettingsRestartAttempts = 0;
	});
	connect(&m_dateTimeSettingsConnectTimeout, &QTimer::timeout, this, [this] {
		if (!m_dateTimeSettingsProxy->isConnected() && !m_stopping) {
			m_dateTimeSettingsProcess.kill();
			scheduleDateTimeSettingsRestart(
				QStringLiteral("Date/time settings service did not become ready within 5 seconds"));
		}
	});

	m_systemKeyProcess.setProgram(systemKeyServicePath());
	m_systemKeyProcess.setArguments({QStringLiteral("--pipe"), m_systemKeyPipeName});
	connect(&m_systemKeyProcess, &QProcess::started,
		this, [this] { m_systemKeyConnectAttempts = 0; connectSystemKeyClient(); });
	connect(&m_systemKeyProcess, &QProcess::finished,
		this, &ServiceManager::handleSystemKeyProcessFinished);
	connect(&m_systemKeyProcess, &QProcess::errorOccurred, this,
		[this](QProcess::ProcessError error) {
			if (!m_stopping && error == QProcess::FailedToStart)
				scheduleSystemKeyRestart(m_systemKeyProcess.errorString());
		});
	connect(m_systemKeyProxy.get(), &SystemKeyServiceProxy::ready, this, [this] {
		m_systemKeyConnectTimeout.stop();
		m_systemKeyRetryTimer.stop();
		m_systemKeyRestartScheduled = false;
		m_systemKeyStabilityTimer.start(30000);
		setSystemKeyState(ServiceState::Connected);
	});
	connect(m_systemKeyProxy.get(), &SystemKeyServiceProxy::connectionError,
		this, [this](const QString& reason) {
			if (!m_stopping && m_systemKeyProcess.state() == QProcess::Running) {
				m_systemKeyProxy->disconnectFromServer();
				m_systemKeyRetryTimer.start(100);
			}
			qCWarning(serviceManagerLog) << "System Key IPC connection issue:" << reason;
		});
	connect(m_systemKeyProxy.get(), &ISystemKey::operationFailed, this,
		[](const QString& method, const QString& code, const QString& message) {
			qCWarning(serviceManagerLog) << "System Key operation failed:" << method << code << message;
		});
	connect(m_systemKeyProxy.get(), &SystemKeyServiceProxy::availabilityChanged,
		this, [this](bool available, const QString& reason) {
			setSystemKeyState(available ? ServiceState::Connected : ServiceState::Unavailable, reason);
		});
	connect(m_systemKeyProxy.get(), &SystemKeyServiceProxy::disconnected, this, [this] {
			if (m_stopping || !m_started || m_systemKeyProcess.state() != QProcess::Running)
				return;
			scheduleSystemKeyRestart(QStringLiteral("System Key service IPC connection was lost"));
		});
	m_systemKeyRetryTimer.setSingleShot(true);
	connect(&m_systemKeyRetryTimer, &QTimer::timeout, this, [this] {
		if (!m_started || m_stopping || m_systemKeyRestartAttempts > 3)
			return;
		if (m_systemKeyRestartScheduled && m_systemKeyProcess.state() != QProcess::NotRunning) {
			m_systemKeyRetryTimer.start(100);
			return;
		}
		if (m_systemKeyProcess.state() == QProcess::NotRunning)
			startSystemKeyService();
		else
			connectSystemKeyClient();
	});
	m_systemKeyConnectTimeout.setSingleShot(true);
	m_systemKeyConnectTimeout.setInterval(5000);
	m_systemKeyStabilityTimer.setSingleShot(true);
	connect(&m_systemKeyStabilityTimer, &QTimer::timeout, this, [this] {
		m_systemKeyRestartAttempts = 0;
	});
	connect(&m_systemKeyConnectTimeout, &QTimer::timeout, this, [this] {
		if (!m_systemKeyProxy->isConnected() && !m_stopping) {
			m_systemKeyProcess.kill();
			scheduleSystemKeyRestart(QStringLiteral("System Key service did not become ready within 5 seconds"));
		}
	});
}

std::shared_ptr<BatteryServiceProxy> ServiceManager::battery() const
{
	return m_batteryProxy;
}

std::shared_ptr<BluetoothServiceProxy> ServiceManager::bluetooth() const
{
	return m_bluetoothProxy;
}

std::shared_ptr<DisplayBrightnessServiceProxy> ServiceManager::displayBrightness() const
{
	return m_displayBrightnessProxy;
}

std::shared_ptr<ControlServiceProxy> ServiceManager::control() const
{
	return m_controlProxy;
}

std::shared_ptr<DateTimeSettingsServiceProxy> ServiceManager::dateTimeSettings() const
{
	return m_dateTimeSettingsProxy;
}

std::shared_ptr<SystemKeyServiceProxy> ServiceManager::systemKey() const
{
	return m_systemKeyProxy;
}

void ServiceManager::start()
{
	if (m_started)
		return;
	m_started = true;
	startBatteryService();
	startBluetoothService();
	startDisplayBrightnessService();
	startControlService();
	startDateTimeSettingsService();
	startSystemKeyService();
}

void ServiceManager::shutdown()
{
	if (m_stopping)
		return;
	m_stopping = true;
	m_retryTimer.stop();
	m_connectTimeout.stop();
	m_stabilityTimer.stop();
	m_bluetoothRetryTimer.stop();
	m_bluetoothConnectTimeout.stop();
	m_bluetoothStabilityTimer.stop();
	m_displayBrightnessRetryTimer.stop();
	m_displayBrightnessConnectTimeout.stop();
	m_displayBrightnessStabilityTimer.stop();
	m_controlRetryTimer.stop();
	m_controlConnectTimeout.stop();
	m_controlStabilityTimer.stop();
	m_dateTimeSettingsRetryTimer.stop();
	m_dateTimeSettingsConnectTimeout.stop();
	m_dateTimeSettingsStabilityTimer.stop();
	m_systemKeyRetryTimer.stop();
	m_systemKeyConnectTimeout.stop();
	m_systemKeyStabilityTimer.stop();
	if (m_batteryProcess.state() == QProcess::NotRunning
		&& m_bluetoothProcess.state() == QProcess::NotRunning
		&& m_displayBrightnessProcess.state() == QProcess::NotRunning
		&& m_controlProcess.state() == QProcess::NotRunning
		&& m_dateTimeSettingsProcess.state() == QProcess::NotRunning
		&& m_systemKeyProcess.state() == QProcess::NotRunning)
		return;

	m_batteryProxy->sendShutdown();
	m_bluetoothProxy->sendShutdown();
	m_displayBrightnessProxy->sendShutdown();
	m_controlProxy->sendShutdown();
	m_dateTimeSettingsProxy->sendShutdown();
	m_systemKeyProxy->sendShutdown();
	QEventLoop shutdownLoop;
	QTimer timeout;
	timeout.setSingleShot(true);
	auto quitWhenServicesStopped = [this, &shutdownLoop] {
		if (m_batteryProcess.state() == QProcess::NotRunning
			&& m_bluetoothProcess.state() == QProcess::NotRunning
			&& m_displayBrightnessProcess.state() == QProcess::NotRunning
			&& m_controlProcess.state() == QProcess::NotRunning
			&& m_dateTimeSettingsProcess.state() == QProcess::NotRunning
			&& m_systemKeyProcess.state() == QProcess::NotRunning)
			shutdownLoop.quit();
	};
	connect(&m_batteryProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&m_bluetoothProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&m_displayBrightnessProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&m_controlProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&m_dateTimeSettingsProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&m_systemKeyProcess, &QProcess::finished, &shutdownLoop, quitWhenServicesStopped);
	connect(&timeout, &QTimer::timeout, &shutdownLoop, [this, &shutdownLoop] {
		if (m_batteryProcess.state() != QProcess::NotRunning)
			m_batteryProcess.kill();
		if (m_bluetoothProcess.state() != QProcess::NotRunning)
			m_bluetoothProcess.kill();
		if (m_displayBrightnessProcess.state() != QProcess::NotRunning)
			m_displayBrightnessProcess.kill();
		if (m_controlProcess.state() != QProcess::NotRunning)
			m_controlProcess.kill();
		if (m_dateTimeSettingsProcess.state() != QProcess::NotRunning)
			m_dateTimeSettingsProcess.kill();
		if (m_systemKeyProcess.state() != QProcess::NotRunning)
			m_systemKeyProcess.kill();
		shutdownLoop.quit();
	});
	timeout.start(3000);
	shutdownLoop.exec();
}

void ServiceManager::startBatteryService()
{
	if (m_stopping || !m_started || m_batteryProcess.state() != QProcess::NotRunning)
		return;
	m_restartScheduled = false;
	m_batteryProxy->disconnectFromServer();
	setState(m_restartAttempts == 0 ? ServiceState::Starting : ServiceState::Reconnecting);
	m_batteryProcess.start();
}

void ServiceManager::connectBatteryClient()
{
	if (m_stopping || m_batteryProxy->isConnected())
		return;
	if (m_connectAttempts == 0)
		m_connectTimeout.start();
	++m_connectAttempts;
	m_batteryProxy->connectToServer(m_pipeName);
	const int delay = qMin(100 * (1 << qMin(m_connectAttempts - 1, 4)), 1000);
	m_retryTimer.start(delay);
}

void ServiceManager::scheduleRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_restartScheduled)
		return;
	m_restartScheduled = true;
	m_connectTimeout.stop();
	m_batteryProxy->disconnectFromServer();
	if (m_batteryProcess.state() != QProcess::NotRunning)
		m_batteryProcess.kill();

	++m_restartAttempts;
	if (m_restartAttempts > 3) {
		m_restartScheduled = false;
		setState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "Battery service restart limit reached:" << reason;
		return;
	}

	setState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_restartAttempts - 1)), 5000);
	m_retryTimer.start(delay);
}

void ServiceManager::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_restartAttempts > 3)
		return;
	if (m_restartScheduled) {
		m_retryTimer.start(qMax(m_retryTimer.remainingTime(), 0));
		return;
	}
	scheduleRestart(QStringLiteral("Battery service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::startBluetoothService()
{
	if (m_stopping || !m_started || m_bluetoothProcess.state() != QProcess::NotRunning)
		return;
	m_bluetoothRestartScheduled = false;
	m_bluetoothProxy->disconnectFromServer();
	setBluetoothState(m_bluetoothRestartAttempts == 0
		? ServiceState::Starting : ServiceState::Reconnecting);
	m_bluetoothProcess.start();
}

void ServiceManager::connectBluetoothClient()
{
	if (m_stopping || m_bluetoothProxy->isConnected())
		return;
	if (m_bluetoothConnectAttempts == 0)
		m_bluetoothConnectTimeout.start();
	++m_bluetoothConnectAttempts;
	m_bluetoothProxy->connectToServer(m_bluetoothPipeName);
	const int delay = qMin(100 * (1 << qMin(m_bluetoothConnectAttempts - 1, 4)), 1000);
	m_bluetoothRetryTimer.start(delay);
}

void ServiceManager::scheduleBluetoothRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_bluetoothRestartScheduled)
		return;
	m_bluetoothRestartScheduled = true;
	m_bluetoothConnectTimeout.stop();
	m_bluetoothProxy->disconnectFromServer();
	if (m_bluetoothProcess.state() != QProcess::NotRunning)
		m_bluetoothProcess.kill();

	++m_bluetoothRestartAttempts;
	if (m_bluetoothRestartAttempts > 3) {
		m_bluetoothRestartScheduled = false;
		setBluetoothState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "Bluetooth service restart limit reached:" << reason;
		return;
	}

	setBluetoothState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_bluetoothRestartAttempts - 1)), 5000);
	m_bluetoothRetryTimer.start(delay);
}

void ServiceManager::handleBluetoothProcessFinished(int exitCode,
	QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_bluetoothRestartAttempts > 3)
		return;
	if (m_bluetoothRestartScheduled) {
		m_bluetoothRetryTimer.start(qMax(m_bluetoothRetryTimer.remainingTime(), 0));
		return;
	}
	scheduleBluetoothRestart(
		QStringLiteral("Bluetooth service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::startDisplayBrightnessService()
{
	if (m_stopping || !m_started || m_displayBrightnessProcess.state() != QProcess::NotRunning)
		return;
	m_displayBrightnessRestartScheduled = false;
	m_displayBrightnessProxy->disconnectFromServer();
	setDisplayBrightnessState(m_displayBrightnessRestartAttempts == 0
		? ServiceState::Starting : ServiceState::Reconnecting);
	m_displayBrightnessProcess.start();
}

void ServiceManager::connectDisplayBrightnessClient()
{
	if (m_stopping || m_displayBrightnessProxy->isConnected())
		return;
	if (m_displayBrightnessConnectAttempts == 0)
		m_displayBrightnessConnectTimeout.start();
	++m_displayBrightnessConnectAttempts;
	m_displayBrightnessProxy->connectToServer(m_displayBrightnessPipeName);
	const int delay = qMin(100 * (1 << qMin(m_displayBrightnessConnectAttempts - 1, 4)), 1000);
	m_displayBrightnessRetryTimer.start(delay);
}

void ServiceManager::scheduleDisplayBrightnessRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_displayBrightnessRestartScheduled)
		return;
	m_displayBrightnessRestartScheduled = true;
	m_displayBrightnessConnectTimeout.stop();
	m_displayBrightnessProxy->disconnectFromServer();
	if (m_displayBrightnessProcess.state() != QProcess::NotRunning)
		m_displayBrightnessProcess.kill();

	++m_displayBrightnessRestartAttempts;
	if (m_displayBrightnessRestartAttempts > 3) {
		m_displayBrightnessRestartScheduled = false;
		setDisplayBrightnessState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "Display brightness service restart limit reached:" << reason;
		return;
	}

	setDisplayBrightnessState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_displayBrightnessRestartAttempts - 1)), 5000);
	m_displayBrightnessRetryTimer.start(delay);
}

void ServiceManager::handleDisplayBrightnessProcessFinished(int exitCode,
	QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_displayBrightnessRestartAttempts > 3)
		return;
	if (m_displayBrightnessRestartScheduled) {
		m_displayBrightnessRetryTimer.start(qMax(m_displayBrightnessRetryTimer.remainingTime(), 0));
		return;
	}
	scheduleDisplayBrightnessRestart(
		QStringLiteral("Display brightness service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::startControlService()
{
	if (m_stopping || !m_started || m_controlProcess.state() != QProcess::NotRunning)
		return;
	m_controlRestartScheduled = false;
	m_controlProxy->disconnectFromServer();
	setControlState(m_controlRestartAttempts == 0
		? ServiceState::Starting : ServiceState::Reconnecting);
	m_controlProcess.start();
}

void ServiceManager::connectControlClient()
{
	if (m_stopping || m_controlProxy->isConnected())
		return;
	if (m_controlConnectAttempts == 0)
		m_controlConnectTimeout.start();
	++m_controlConnectAttempts;
	m_controlProxy->connectToServer(m_controlPipeName);
	const int delay = qMin(100 * (1 << qMin(m_controlConnectAttempts - 1, 4)), 1000);
	m_controlRetryTimer.start(delay);
}

void ServiceManager::scheduleControlRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_controlRestartScheduled)
		return;
	m_controlRestartScheduled = true;
	m_controlConnectTimeout.stop();
	m_controlProxy->disconnectFromServer();
	if (m_controlProcess.state() != QProcess::NotRunning)
		m_controlProcess.kill();

	++m_controlRestartAttempts;
	if (m_controlRestartAttempts > 3) {
		m_controlRestartScheduled = false;
		setControlState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "Control service restart limit reached:" << reason;
		return;
	}

	setControlState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_controlRestartAttempts - 1)), 5000);
	m_controlRetryTimer.start(delay);
}

void ServiceManager::handleControlProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_controlRestartAttempts > 3)
		return;
	if (m_controlRestartScheduled) {
		m_controlRetryTimer.start(qMax(m_controlRetryTimer.remainingTime(), 0));
		return;
	}
	scheduleControlRestart(QStringLiteral("Control service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::startDateTimeSettingsService()
{
	if (m_stopping || !m_started || m_dateTimeSettingsProcess.state() != QProcess::NotRunning)
		return;
	m_dateTimeSettingsRestartScheduled = false;
	m_dateTimeSettingsProxy->disconnectFromServer();
	setDateTimeSettingsState(m_dateTimeSettingsRestartAttempts == 0
		? ServiceState::Starting : ServiceState::Reconnecting);
	m_dateTimeSettingsProcess.start();
}

void ServiceManager::connectDateTimeSettingsClient()
{
	if (m_stopping || m_dateTimeSettingsProxy->isConnected())
		return;
	if (m_dateTimeSettingsConnectAttempts == 0)
		m_dateTimeSettingsConnectTimeout.start();
	++m_dateTimeSettingsConnectAttempts;
	m_dateTimeSettingsProxy->connectToServer(m_dateTimeSettingsPipeName);
	const int delay = qMin(100 * (1 << qMin(m_dateTimeSettingsConnectAttempts - 1, 4)), 1000);
	m_dateTimeSettingsRetryTimer.start(delay);
}

void ServiceManager::scheduleDateTimeSettingsRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_dateTimeSettingsRestartScheduled)
		return;
	m_dateTimeSettingsRestartScheduled = true;
	m_dateTimeSettingsConnectTimeout.stop();
	m_dateTimeSettingsProxy->disconnectFromServer();
	if (m_dateTimeSettingsProcess.state() != QProcess::NotRunning)
		m_dateTimeSettingsProcess.kill();

	++m_dateTimeSettingsRestartAttempts;
	if (m_dateTimeSettingsRestartAttempts > 3) {
		m_dateTimeSettingsRestartScheduled = false;
		setDateTimeSettingsState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "Date/time settings service restart limit reached:" << reason;
		return;
	}

	setDateTimeSettingsState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_dateTimeSettingsRestartAttempts - 1)), 5000);
	m_dateTimeSettingsRetryTimer.start(delay);
}

void ServiceManager::handleDateTimeSettingsProcessFinished(int exitCode,
	QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_dateTimeSettingsRestartAttempts > 3)
		return;
	if (m_dateTimeSettingsRestartScheduled) {
		m_dateTimeSettingsRetryTimer.start(qMax(m_dateTimeSettingsRetryTimer.remainingTime(), 0));
		return;
	}
	scheduleDateTimeSettingsRestart(
		QStringLiteral("Date/time settings service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::startSystemKeyService()
{
	if (m_stopping || !m_started || m_systemKeyProcess.state() != QProcess::NotRunning)
		return;
	m_systemKeyRestartScheduled = false;
	m_systemKeyProxy->disconnectFromServer();
	setSystemKeyState(m_systemKeyRestartAttempts == 0
		? ServiceState::Starting : ServiceState::Reconnecting);
	m_systemKeyProcess.start();
}

void ServiceManager::connectSystemKeyClient()
{
	if (m_stopping || m_systemKeyProxy->isConnected())
		return;
	if (m_systemKeyConnectAttempts == 0)
		m_systemKeyConnectTimeout.start();
	++m_systemKeyConnectAttempts;
	m_systemKeyProxy->connectToServer(m_systemKeyPipeName);
	const int delay = qMin(100 * (1 << qMin(m_systemKeyConnectAttempts - 1, 4)), 1000);
	m_systemKeyRetryTimer.start(delay);
}

void ServiceManager::scheduleSystemKeyRestart(const QString& reason)
{
	if (m_stopping || !m_started || m_systemKeyRestartScheduled)
		return;
	m_systemKeyRestartScheduled = true;
	m_systemKeyConnectTimeout.stop();
	m_systemKeyProxy->disconnectFromServer();
	if (m_systemKeyProcess.state() != QProcess::NotRunning)
		m_systemKeyProcess.kill();

	++m_systemKeyRestartAttempts;
	if (m_systemKeyRestartAttempts > 3) {
		m_systemKeyRestartScheduled = false;
		setSystemKeyState(ServiceState::Failed, reason);
		qCCritical(serviceManagerLog) << "System Key service restart limit reached:" << reason;
		return;
	}

	setSystemKeyState(ServiceState::Reconnecting, reason);
	const int delay = qMin(100 * (1 << (m_systemKeyRestartAttempts - 1)), 5000);
	m_systemKeyRetryTimer.start(delay);
}

void ServiceManager::handleSystemKeyProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
	if (m_stopping || m_systemKeyRestartAttempts > 3)
		return;
	if (m_systemKeyRestartScheduled) {
		m_systemKeyRetryTimer.start(qMax(m_systemKeyRetryTimer.remainingTime(), 0));
		return;
	}
	scheduleSystemKeyRestart(QStringLiteral("System Key service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::setState(ServiceState state, const QString& reason)
{
	m_batteryProxy->setServiceState(state, reason);
	emit serviceStateChanged(state, reason);
}

void ServiceManager::setBluetoothState(ServiceState state, const QString& reason)
{
	m_bluetoothProxy->setServiceState(state, reason);
	emit bluetoothStateChanged(state, reason);
}

void ServiceManager::setDisplayBrightnessState(ServiceState state, const QString& reason)
{
	m_displayBrightnessProxy->setServiceState(state, reason);
	emit displayBrightnessStateChanged(state, reason);
}

void ServiceManager::setControlState(ServiceState state, const QString& reason)
{
	emit controlStateChanged(state, reason);
}

void ServiceManager::setDateTimeSettingsState(ServiceState state, const QString& reason)
{
	emit dateTimeSettingsStateChanged(state, reason);
}

void ServiceManager::setSystemKeyState(ServiceState state, const QString& reason)
{
	emit systemKeyStateChanged(state, reason);
}

QString ServiceManager::batteryServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("battery_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}

QString ServiceManager::bluetoothServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("bluetooth_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}

QString ServiceManager::displayBrightnessServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("display_brightness_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}

QString ServiceManager::controlServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("control_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}

QString ServiceManager::dateTimeSettingsServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("date_time_settings_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}

QString ServiceManager::systemKeyServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("system_key_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}
