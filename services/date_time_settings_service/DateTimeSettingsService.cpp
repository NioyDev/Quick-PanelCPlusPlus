#include "DateTimeSettingsService.h"

#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>
#include <QStringList>

Q_LOGGING_CATEGORY(dateTimeSettingsServiceLog, "quickpanel.datetime.service")

DateTimeSettingsService::DateTimeSettingsService(
	std::unique_ptr<IDateTimeSettingsBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	m_threadPool.setMaxThreadCount(1);
	connect(&m_server, &IpcServer::messageReceived,
		this, &DateTimeSettingsService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected,
		this, &DateTimeSettingsService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(dateTimeSettingsServiceLog) << "Rejected invalid IPC frame:" << reason;
		});
}

DateTimeSettingsService::~DateTimeSettingsService()
{
	m_threadPool.waitForDone();
}

bool DateTimeSettingsService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("Date/time settings backend factory returned null");
		return false;
	}
	return m_server.listen(pipeName, error);
}

void DateTimeSettingsService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("hello")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				m_server.send(socket, {
					{QStringLiteral("type"), QStringLiteral("control")},
					{QStringLiteral("name"), QStringLiteral("error")},
					{QStringLiteral("error"), IpcProtocol::makeError(
						QStringLiteral("ProtocolMismatch"), QStringLiteral("Unsupported IPC protocol version"))}
				});
				socket->disconnectFromServer();
				return;
			}
			m_readyClients.insert(socket);
			sendReady(socket);
			return;
		}
		if (name == QLatin1String("shutdown")) {
			requestShutdown();
			return;
		}
		m_server.send(socket, {
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("error")},
			{QStringLiteral("error"), IpcProtocol::makeError(
				QStringLiteral("InvalidControl"), QStringLiteral("Unknown control message"))}
		});
		return;
	}

	if (type != QLatin1String("request") || !m_readyClients.contains(socket)) {
		qCWarning(dateTimeSettingsServiceLog) << "Ignoring request before protocol handshake";
		return;
	}

	const QString id = message.value(QStringLiteral("id")).toString();
	const QString method = message.value(QStringLiteral("method")).toString();
	if (id.isEmpty() || method.isEmpty()) {
		sendResponse(socket, id, false, QStringLiteral("Request requires id and method"));
		return;
	}
	if (method != QLatin1String("datetime.settings.open")) {
		m_server.send(socket, {
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("response")},
			{QStringLiteral("error"), IpcProtocol::makeError(
				QStringLiteral("MethodNotFound"), QStringLiteral("Unknown date/time settings method"))}
		});
		return;
	}

	++m_pendingOperations;
	QPointer<DateTimeSettingsService> self(this);
	QPointer<QLocalSocket> guardedSocket(socket);
	m_threadPool.start([self, guardedSocket, id, backend = m_backend.get()] {
		if (!self)
			return;
		QString error;
		const bool success = backend->openDateTimeSettings(&error);
		QMetaObject::invokeMethod(self, [self, guardedSocket, id, success, error] {
			if (!self)
				return;
			--self->m_pendingOperations;
			if (guardedSocket)
				self->sendResponse(guardedSocket, id, success, error);
			self->finishShutdownIfIdle();
		}, Qt::QueuedConnection);
	});
}

void DateTimeSettingsService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		requestShutdown();
}

void DateTimeSettingsService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("date_time_settings")}
	});
}

void DateTimeSettingsService::sendResponse(QLocalSocket* socket, const QString& id,
	bool success, const QString& error)
{
	QJsonObject response{
		{QStringLiteral("id"), id},
		{QStringLiteral("type"), QStringLiteral("response")}
	};
	if (success) {
		response.insert(QStringLiteral("result"), QJsonObject{{QStringLiteral("opened"), true}});
	} else {
		response.insert(QStringLiteral("error"), IpcProtocol::makeError(
			QStringLiteral("LaunchFailed"),
			error.isEmpty() ? QStringLiteral("Unable to open date/time settings") : error));
	}
	m_server.send(socket, response);
}

void DateTimeSettingsService::requestShutdown()
{
	if (m_shutdownRequested)
		return;
	m_shutdownRequested = true;
	QMetaObject::invokeMethod(this, [this] {
		m_server.close();
		m_serverClosed = true;
		finishShutdownIfIdle();
	}, Qt::QueuedConnection);
}

void DateTimeSettingsService::finishShutdownIfIdle()
{
	if (m_shutdownRequested && m_serverClosed && m_pendingOperations == 0)
		QCoreApplication::quit();
}
