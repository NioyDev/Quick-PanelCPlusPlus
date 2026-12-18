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
	, m_pipeName(QStringLiteral("quickpanel_battery"))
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
}

std::shared_ptr<BatteryServiceProxy> ServiceManager::battery() const
{
	return m_batteryProxy;
}

void ServiceManager::start()
{
	if (m_started)
		return;
	m_started = true;
	startBatteryService();
}

void ServiceManager::shutdown()
{
	if (m_stopping)
		return;
	m_stopping = true;
	m_retryTimer.stop();
	m_connectTimeout.stop();
	m_stabilityTimer.stop();
	if (m_batteryProcess.state() == QProcess::NotRunning)
		return;

	setState(ServiceState::Reconnecting, QStringLiteral("Shutting down battery service"));
	m_batteryProxy->sendShutdown();

	QEventLoop shutdownLoop;
	QTimer timeout;
	timeout.setSingleShot(true);
	connect(&m_batteryProcess, &QProcess::finished, &shutdownLoop, &QEventLoop::quit);
	connect(&timeout, &QTimer::timeout, &shutdownLoop, [this, &shutdownLoop] {
		if (m_batteryProcess.state() != QProcess::NotRunning)
			m_batteryProcess.kill();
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
	if (m_stopping)
		return;
	if (m_restartScheduled) {
		m_retryTimer.start(qMax(m_retryTimer.remainingTime(), 0));
		return;
	}
	scheduleRestart(QStringLiteral("Battery service exited unexpectedly (code %1, status %2)")
		.arg(exitCode).arg(static_cast<int>(exitStatus)));
}

void ServiceManager::setState(ServiceState state, const QString& reason)
{
	m_batteryProxy->setServiceState(state, reason);
	emit serviceStateChanged(state, reason);
}

QString ServiceManager::batteryServicePath() const
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(
		QStringLiteral("battery_service") + QStringLiteral(APP_EXECUTABLE_SUFFIX));
}
