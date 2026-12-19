#include "DisplayBrightnessService.h"

#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>

Q_LOGGING_CATEGORY(displayBrightnessServiceLog, "quickpanel.display_brightness.service")

namespace {
QJsonObject snapshotToJson(const DisplayBrightnessSnapshot& snapshot)
{
	return {
		{QStringLiteral("available"), snapshot.available},
		{QStringLiteral("percent"), snapshot.percent},
		{QStringLiteral("reason"), snapshot.reason}
	};
}
}

DisplayBrightnessService::DisplayBrightnessService(
	std::unique_ptr<IDisplayBrightnessBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	connect(&m_server, &IpcServer::messageReceived,
		this, &DisplayBrightnessService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected,
		this, &DisplayBrightnessService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(displayBrightnessServiceLog) << "Rejected invalid IPC frame:" << reason;
		});
	m_snapshotTimer.setInterval(5000);
	connect(&m_snapshotTimer, &QTimer::timeout,
		this, &DisplayBrightnessService::publishSnapshot);
}

bool DisplayBrightnessService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("Display brightness backend factory returned null");
		return false;
	}
	if (!m_server.listen(pipeName, error))
		return false;
	m_snapshotTimer.start();
	return true;
}

void DisplayBrightnessService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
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
			publishSnapshot();
			return;
		}
		if (name == QLatin1String("shutdown")) {
			QCoreApplication::quit();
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
		qCWarning(displayBrightnessServiceLog) << "Ignoring request before protocol handshake";
		return;
	}

	const QString id = message.value(QStringLiteral("id")).toString();
	const QString method = message.value(QStringLiteral("method")).toString();
	const QJsonObject params = message.value(QStringLiteral("params")).toObject();
	if (id.isEmpty() || method.isEmpty()) {
		sendResponse(socket, id, {}, IpcProtocol::makeError(
			QStringLiteral("InvalidRequest"), QStringLiteral("Request requires id and method")));
		return;
	}

	QPointer<DisplayBrightnessService> self(this);
	QPointer<QLocalSocket> guardedSocket(socket);
	if (method == QLatin1String("display_brightness.snapshot")) {
		m_backend->readSnapshot([self, guardedSocket, id](DisplayBrightnessSnapshot snapshot) {
			if (!self)
				return;
			QMetaObject::invokeMethod(self, [self, guardedSocket, id, snapshot = std::move(snapshot)] {
				if (!self || !guardedSocket)
					return;
				self->broadcastSnapshot(snapshot);
				self->sendResponse(guardedSocket, id, snapshotToJson(snapshot));
			}, Qt::QueuedConnection);
		});
		return;
	}

	if (method == QLatin1String("display_brightness.set")) {
		if (!params.value(QStringLiteral("percent")).isDouble()) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("percent must be an integer")));
			return;
		}
		const double requested = params.value(QStringLiteral("percent")).toDouble();
		if (requested < 0 || requested > 100 || requested != static_cast<int>(requested)) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("percent must be between 0 and 100")));
			return;
		}
		m_backend->setBrightnessPercent(static_cast<int>(requested),
			[self, guardedSocket, id](DisplayBrightnessOperationResult result) {
				if (!self)
					return;
				QMetaObject::invokeMethod(self,
					[self, guardedSocket, id, result = std::move(result)] {
						if (!self || !guardedSocket)
							return;
						self->broadcastSnapshot(result.snapshot);
						if (result.success) {
							self->sendResponse(guardedSocket, id, {
								{QStringLiteral("success"), true},
								{QStringLiteral("snapshot"), snapshotToJson(result.snapshot)}
							});
						} else {
							self->sendResponse(guardedSocket, id, {}, IpcProtocol::makeError(
								result.errorCode.isEmpty() ? QStringLiteral("OperationFailed") : result.errorCode,
								result.message.isEmpty() ? QStringLiteral("Unable to set display brightness") : result.message));
						}
					}, Qt::QueuedConnection);
			});
		return;
	}

	sendResponse(socket, id, {}, IpcProtocol::makeError(
		QStringLiteral("MethodNotFound"), QStringLiteral("Unknown display brightness method")));
}

void DisplayBrightnessService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		QCoreApplication::quit();
}

void DisplayBrightnessService::publishSnapshot()
{
	if (m_readyClients.isEmpty())
		return;

	QPointer<DisplayBrightnessService> self(this);
	m_backend->readSnapshot([self](DisplayBrightnessSnapshot snapshot) {
		if (!self)
			return;
		QMetaObject::invokeMethod(self, [self, snapshot = std::move(snapshot)] {
			if (self)
				self->broadcastSnapshot(snapshot);
		}, Qt::QueuedConnection);
	});
}

void DisplayBrightnessService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("display_brightness")}
	});
}

void DisplayBrightnessService::sendResponse(QLocalSocket* socket, const QString& id,
	const QJsonObject& result, const QJsonObject& error)
{
	QJsonObject response{
		{QStringLiteral("id"), id},
		{QStringLiteral("type"), QStringLiteral("response")}
	};
	if (error.isEmpty())
		response.insert(QStringLiteral("result"), result);
	else
		response.insert(QStringLiteral("error"), error);
	m_server.send(socket, response);
}

void DisplayBrightnessService::broadcastSnapshot(const DisplayBrightnessSnapshot& snapshot)
{
	const QJsonObject event{
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("display_brightness.snapshot")},
		{QStringLiteral("data"), snapshotToJson(snapshot)}
	};
	for (QLocalSocket* socket : m_readyClients)
		m_server.send(socket, event);
}
