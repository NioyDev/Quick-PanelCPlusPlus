#include "SystemKeyService.h"

#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>

Q_LOGGING_CATEGORY(systemKeyServiceLog, "quickpanel.systemkey.service")

namespace {
QJsonObject shortcutToJson(const ShortcutItem& shortcut)
{
	return {
		{QStringLiteral("displayKey"), shortcut.displayKey},
		{QStringLiteral("rawKey"), shortcut.rawKey},
		{QStringLiteral("command"), shortcut.command},
		{QStringLiteral("description"), shortcut.description}
	};
}

QJsonObject snapshotToJson(const SystemKeySnapshot& snapshot)
{
	QJsonArray shortcuts;
	for (const ShortcutItem& shortcut : snapshot.shortcuts)
		shortcuts.append(shortcutToJson(shortcut));
	return {
		{QStringLiteral("repeatEnabled"), snapshot.repeatEnabled},
		{QStringLiteral("repeatDelayMs"), snapshot.repeatDelayMs},
		{QStringLiteral("repeatRate"), snapshot.repeatRate},
		{QStringLiteral("currentLayout"), snapshot.currentLayout},
		{QStringLiteral("reservedToggleShortcut"), snapshot.reservedToggleShortcut},
		{QStringLiteral("repeatToggleSupported"), snapshot.repeatToggleSupported},
		{QStringLiteral("toggleAvailable"), snapshot.toggleAvailable},
		{QStringLiteral("toggleUnavailableReason"), snapshot.toggleUnavailableReason},
		{QStringLiteral("shortcuts"), shortcuts}
	};
}
}

SystemKeyService::SystemKeyService(std::unique_ptr<ISystemKeyBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	connect(&m_server, &IpcServer::messageReceived,
		this, &SystemKeyService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected,
		this, &SystemKeyService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(systemKeyServiceLog) << "Rejected invalid IPC frame:" << reason;
		});
}

SystemKeyService::~SystemKeyService() = default;

bool SystemKeyService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("System Key backend factory returned null");
		return false;
	}
	m_backend->setToggleRequestedCallback([this] {
		QPointer<SystemKeyService> self(this);
		QMetaObject::invokeMethod(this, [self] {
			if (self)
				self->broadcastToggleRequested();
		}, Qt::QueuedConnection);
	});
	return m_server.listen(pipeName, error);
}

void SystemKeyService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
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
			sendSnapshot(socket);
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
		qCWarning(systemKeyServiceLog) << "Ignoring request before protocol handshake";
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

	if (method == QLatin1String("system_key.snapshot")) {
		QString error;
		const SystemKeySnapshot snapshot = m_backend->readSnapshot(&error);
		if (!error.isEmpty()) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(QStringLiteral("Unavailable"), error));
			return;
		}
		sendResponse(socket, id, {{QStringLiteral("snapshot"), snapshotToJson(snapshot)}});
		return;
	}

	QString error;
	bool success = false;
	QString subject;
	if (method == QLatin1String("system_key.repeat.enabled.set")) {
		const QJsonValue value = params.value(QStringLiteral("enabled"));
		if (!value.isBool()) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("enabled must be a boolean")));
			return;
		}
		subject = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
		success = m_backend->setKeyRepeatEnabled(value.toBool(), &error);
	} else if (method == QLatin1String("system_key.repeat.delay.set")) {
		const QJsonValue value = params.value(QStringLiteral("delayMs"));
		if (!value.isDouble() || value.toDouble() < 0 || value.toDouble() > 1000
			|| value.toDouble() != static_cast<int>(value.toDouble())) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("delayMs must be an integer between 0 and 1000")));
			return;
		}
		const int delay = static_cast<int>(value.toDouble());
		subject = QString::number(delay);
		success = m_backend->setKeyRepeatDelay(delay, &error);
	} else if (method == QLatin1String("system_key.repeat.rate.set")) {
		const QJsonValue value = params.value(QStringLiteral("rate"));
		if (!value.isDouble() || value.toDouble() < 1 || value.toDouble() > 100
			|| value.toDouble() != static_cast<int>(value.toDouble())) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("rate must be an integer between 1 and 100")));
			return;
		}
		const int rate = static_cast<int>(value.toDouble());
		subject = QString::number(rate);
		success = m_backend->setKeyRepeatRate(rate, &error);
	} else if (method == QLatin1String("system_key.layout.set")) {
		const QJsonValue value = params.value(QStringLiteral("layoutId"));
		const QString layoutId = value.toString().trimmed();
		if (!value.isString() || layoutId.isEmpty() || layoutId.size() > 64) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("layoutId must be a non-empty string of at most 64 characters")));
			return;
		}
		subject = layoutId;
		success = m_backend->setLayout(layoutId, &error);
	} else if (method == QLatin1String("system_key.shortcut.add")) {
		const QJsonObject value = params.value(QStringLiteral("shortcut")).toObject();
		ShortcutItem item{
			value.value(QStringLiteral("displayKey")).toString(),
			value.value(QStringLiteral("rawKey")).toString().trimmed(),
			value.value(QStringLiteral("command")).toString().trimmed(),
			value.value(QStringLiteral("description")).toString().trimmed()
		};
		if (!params.value(QStringLiteral("shortcut")).isObject() || item.rawKey.isEmpty()
			|| item.rawKey.size() > 128 || item.command.isEmpty() || item.command.size() > 2048
			|| item.description.size() > 512 || item.displayKey.size() > 128) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("Shortcut fields are missing or exceed their size limits")));
			return;
		}
		subject = item.rawKey;
		success = m_backend->addShortcut(item, &error);
	} else if (method == QLatin1String("system_key.shortcut.remove")) {
		const QJsonValue value = params.value(QStringLiteral("rawKey"));
		subject = value.toString().trimmed();
		if (!value.isString() || subject.isEmpty() || subject.size() > 128) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("rawKey must be a non-empty string of at most 128 characters")));
			return;
		}
		success = m_backend->removeShortcut(subject, &error);
	} else {
		sendResponse(socket, id, {}, IpcProtocol::makeError(
			QStringLiteral("MethodNotFound"), QStringLiteral("Unknown System Key method")));
		return;
	}

	if (!success) {
		sendResponse(socket, id, {}, IpcProtocol::makeError(
			error.startsWith(QStringLiteral("Unsupported:")) ? QStringLiteral("Unsupported") : QStringLiteral("OperationFailed"),
			error.isEmpty() ? QStringLiteral("System Key operation failed") : error));
		return;
	}

	QString snapshotError;
	const SystemKeySnapshot snapshot = m_backend->readSnapshot(&snapshotError);
	if (!snapshotError.isEmpty()) {
		sendResponse(socket, id, {}, IpcProtocol::makeError(QStringLiteral("Unavailable"), snapshotError));
		return;
	}
	const QJsonObject snapshotJson = snapshotToJson(snapshot);
	m_server.broadcast({
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("system_key.snapshot")},
		{QStringLiteral("data"), snapshotJson}
	});
	sendResponse(socket, id, {
		{QStringLiteral("subject"), subject},
		{QStringLiteral("snapshot"), snapshotJson}
	});
}

void SystemKeyService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		requestShutdown();
}

void SystemKeyService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("system_key")}
	});
}

void SystemKeyService::sendSnapshot(QLocalSocket* socket)
{
	QString error;
	const SystemKeySnapshot snapshot = m_backend->readSnapshot(&error);
	if (!error.isEmpty()) {
		m_server.send(socket, {
			{QStringLiteral("type"), QStringLiteral("event")},
			{QStringLiteral("name"), QStringLiteral("system_key.unavailable")},
			{QStringLiteral("data"), IpcProtocol::makeError(QStringLiteral("Unavailable"), error)}
		});
		return;
	}
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("system_key.snapshot")},
		{QStringLiteral("data"), snapshotToJson(snapshot)}
	});
}

void SystemKeyService::broadcastToggleRequested()
{
	if (m_shutdownRequested || m_readyClients.isEmpty())
		return;
	m_server.broadcast({
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("system_key.toggle_requested")},
		{QStringLiteral("data"), QJsonObject{}}
	});
}

void SystemKeyService::sendResponse(QLocalSocket* socket, const QString& id,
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

void SystemKeyService::requestShutdown()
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

void SystemKeyService::finishShutdownIfIdle()
{
	if (m_shutdownRequested && m_serverClosed)
		QCoreApplication::quit();
}
