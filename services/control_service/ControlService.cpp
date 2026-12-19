#include "ControlService.h"

#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>

Q_LOGGING_CATEGORY(controlServiceLog, "quickpanel.control.service")

namespace {
QJsonObject mediaToJson(const MediaInfo& media)
{
	return {
		{QStringLiteral("title"), media.title},
		{QStringLiteral("artist"), media.artist},
		{QStringLiteral("artPath"), QDir::fromNativeSeparators(media.artPath)},
		{QStringLiteral("isPlaying"), media.isPlaying},
		{QStringLiteral("sessionActive"), media.sessionActive}
	};
}

QJsonObject snapshotToJson(const ControlSnapshot& snapshot)
{
	return {
		{QStringLiteral("volumeAvailable"), snapshot.volumeAvailable},
		{QStringLiteral("volumePercent"), snapshot.volumePercent},
		{QStringLiteral("volumeReason"), snapshot.volumeReason},
		{QStringLiteral("media"), mediaToJson(snapshot.media)}
	};
}

bool sameSnapshot(const ControlSnapshot& left, const ControlSnapshot& right)
{
	return left.volumeAvailable == right.volumeAvailable
		&& left.volumePercent == right.volumePercent
		&& left.volumeReason == right.volumeReason
		&& left.media.title == right.media.title
		&& left.media.artist == right.media.artist
		&& left.media.artPath == right.media.artPath
		&& left.media.isPlaying == right.media.isPlaying
		&& left.media.sessionActive == right.media.sessionActive;
}
}

ControlService::ControlService(std::unique_ptr<IControlBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	m_threadPool.setMaxThreadCount(1);
	connect(&m_server, &IpcServer::messageReceived, this, &ControlService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected, this, &ControlService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(controlServiceLog) << "Rejected invalid IPC frame:" << reason;
		});
	m_snapshotTimer.setInterval(1000);
	connect(&m_snapshotTimer, &QTimer::timeout, this, &ControlService::pollSnapshot);
}

ControlService::~ControlService()
{
	m_threadPool.waitForDone();
}

bool ControlService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("Control backend factory returned null");
		return false;
	}
	if (!m_server.listen(pipeName, error))
		return false;
	m_snapshotTimer.start();
	return true;
}

void ControlService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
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
			pollSnapshot();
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
		qCWarning(controlServiceLog) << "Ignoring request before protocol handshake";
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

	if (method == QLatin1String("control.snapshot")) {
		runOperation(socket, id, [](IControlBackend& backend) {
			OperationResult result;
			result.snapshot = backend.readSnapshot();
			return result;
		});
		return;
	}

	if (method == QLatin1String("control.volume.set")) {
		const QJsonValue volumeValue = params.value(QStringLiteral("volumePercent"));
		if (!volumeValue.isDouble() || volumeValue.toDouble() < 0 || volumeValue.toDouble() > 100
			|| volumeValue.toDouble() != static_cast<int>(volumeValue.toDouble())) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("volumePercent must be an integer between 0 and 100")));
			return;
		}
		const int volume = static_cast<int>(volumeValue.toDouble());
		runOperation(socket, id, [volume](IControlBackend& backend) {
			OperationResult result;
			result.success = backend.setVolume(volume, &result.message);
			result.errorCode = QStringLiteral("OperationFailed");
			result.snapshot = backend.readSnapshot();
			return result;
		});
		return;
	}

	if (method == QLatin1String("control.media.command")) {
		const QString command = params.value(QStringLiteral("command")).toString();
		if (command != QLatin1String("previous") && command != QLatin1String("play-pause")
			&& command != QLatin1String("next")) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("Unsupported media command")));
			return;
		}
		runOperation(socket, id, [command](IControlBackend& backend) {
			OperationResult result;
			result.success = backend.runMediaCommand(command, &result.message);
			result.errorCode = QStringLiteral("OperationFailed");
			result.snapshot = backend.readSnapshot();
			return result;
		});
		return;
	}

	sendResponse(socket, id, {}, IpcProtocol::makeError(
		QStringLiteral("MethodNotFound"), QStringLiteral("Unknown control method")));
}

void ControlService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		requestShutdown();
}

void ControlService::pollSnapshot()
{
	if (m_shutdownRequested || m_readyClients.isEmpty() || m_pendingOperations > 0)
		return;
	runOperation(nullptr, {}, [](IControlBackend& backend) {
		OperationResult result;
		result.snapshot = backend.readSnapshot();
		return result;
	});
}

void ControlService::runOperation(QLocalSocket* socket, const QString& id,
	std::function<OperationResult(IControlBackend&)> operation)
{
	++m_pendingOperations;
	QPointer<ControlService> self(this);
	QPointer<QLocalSocket> guardedSocket(socket);
	m_threadPool.start([self, guardedSocket, id, backend = m_backend.get(),
		operation = std::move(operation)]() mutable {
		if (!self)
			return;
		OperationResult result = operation(*backend);
		QMetaObject::invokeMethod(self, [self, guardedSocket, id, result = std::move(result)]() mutable {
			if (!self)
				return;
			--self->m_pendingOperations;
			self->updateSnapshot(result.snapshot);
			if (!guardedSocket) {
				self->finishShutdownIfIdle();
				return;
			}
			if (result.success) {
				self->sendResponse(guardedSocket, id, {
					{QStringLiteral("success"), true},
					{QStringLiteral("snapshot"), snapshotToJson(result.snapshot)}
				});
			} else {
				QJsonObject error = IpcProtocol::makeError(
					result.errorCode.isEmpty() ? QStringLiteral("OperationFailed") : result.errorCode,
					result.message.isEmpty() ? QStringLiteral("Control operation failed") : result.message);
				error.insert(QStringLiteral("snapshot"), snapshotToJson(result.snapshot));
				self->sendResponse(guardedSocket, id, {}, error);
			}
			self->finishShutdownIfIdle();
		}, Qt::QueuedConnection);
	});
}

void ControlService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("control")}
	});
}

void ControlService::sendResponse(QLocalSocket* socket, const QString& id,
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

void ControlService::updateSnapshot(const ControlSnapshot& snapshot, bool force)
{
	if (!force && m_hasSnapshot && sameSnapshot(m_snapshot, snapshot))
		return;
	m_snapshot = snapshot;
	m_hasSnapshot = true;
	broadcastSnapshot(snapshot);
}

void ControlService::broadcastSnapshot(const ControlSnapshot& snapshot)
{
	const QJsonObject event{
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("control.snapshot")},
		{QStringLiteral("data"), snapshotToJson(snapshot)}
	};
	for (QLocalSocket* socket : m_readyClients)
		m_server.send(socket, event);
}

void ControlService::requestShutdown()
{
	if (m_shutdownRequested)
		return;
	m_shutdownRequested = true;
	m_snapshotTimer.stop();
	QMetaObject::invokeMethod(this, [this] {
		m_server.close();
		m_serverClosed = true;
		finishShutdownIfIdle();
	}, Qt::QueuedConnection);
}

void ControlService::finishShutdownIfIdle()
{
	if (m_shutdownRequested && m_serverClosed && m_pendingOperations == 0)
		QCoreApplication::quit();
}

