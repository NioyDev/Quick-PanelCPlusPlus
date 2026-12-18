#include "BatteryService.h"

#include "BatteryJson.h"
#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QUuid>

Q_LOGGING_CATEGORY(batteryServiceRuntimeLog, "quickpanel.battery.runtime")

BatteryService::BatteryService(std::unique_ptr<IBatteryBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	connect(&m_server, &IpcServer::messageReceived,
		this, &BatteryService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected,
		this, &BatteryService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(batteryServiceRuntimeLog) << "Rejected invalid IPC frame:" << reason;
		});
	m_snapshotTimer.setInterval(5000);
	connect(&m_snapshotTimer, &QTimer::timeout, this, &BatteryService::publishSnapshot);
}

bool BatteryService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("Battery backend factory returned null");
		return false;
	}
	if (!m_server.listen(pipeName, error))
		return false;
	m_snapshotTimer.start();
	return true;
}

void BatteryService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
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
		qCWarning(batteryServiceRuntimeLog) << "Ignoring request before protocol handshake";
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

	QPointer<BatteryService> self(this);
	QPointer<QLocalSocket> guardedSocket(socket);
	if (method == QLatin1String("battery.snapshot") || method == QLatin1String("battery.profiles.list")) {
		m_backend->readSnapshot([self, guardedSocket, id, method](BatterySnapshot snapshot) {
			if (!self)
				return;
			QMetaObject::invokeMethod(self, [self, guardedSocket, id, method, snapshot = std::move(snapshot)] {
				if (!self || !guardedSocket)
					return;
				self->updateSnapshot(snapshot, true);
				if (method == QLatin1String("battery.snapshot")) {
					self->sendResponse(guardedSocket, id, batterySnapshotToJson(snapshot));
				} else {
					self->sendResponse(guardedSocket, id, {
						{QStringLiteral("availableProfiles"), batterySnapshotToJson(snapshot).value(QStringLiteral("availableProfiles"))},
						{QStringLiteral("currentProfile"), snapshot.currentProfile
							? QJsonValue(powerProfileName(*snapshot.currentProfile)) : QJsonValue(QJsonValue::Null)}
					});
				}
			}, Qt::QueuedConnection);
		});
		return;
	}

	if (method == QLatin1String("battery.profile.set")) {
		const auto profile = powerProfileFromName(params.value(QStringLiteral("profile")).toString());
		if (!profile) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("Unknown power profile")));
			return;
		}
		m_backend->setProfile(*profile, [self, guardedSocket, id](BatteryOperationResult result) {
			if (!self)
				return;
			QMetaObject::invokeMethod(self, [self, guardedSocket, id, result = std::move(result)] {
				if (!self || !guardedSocket)
					return;
				self->updateSnapshot(result.snapshot, true);
				if (result.success) {
					self->sendResponse(guardedSocket, id, {
						{QStringLiteral("success"), true},
						{QStringLiteral("snapshot"), batterySnapshotToJson(result.snapshot)}
					});
				} else {
					self->sendResponse(guardedSocket, id, {}, IpcProtocol::makeError(
						result.errorCode.isEmpty() ? QStringLiteral("OperationFailed") : result.errorCode,
						result.message.isEmpty() ? QStringLiteral("Unable to apply power profile") : result.message));
				}
			}, Qt::QueuedConnection);
		});
		return;
	}

	sendResponse(socket, id, {}, IpcProtocol::makeError(
		QStringLiteral("MethodNotFound"), QStringLiteral("Unknown battery method")));
}

void BatteryService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		QCoreApplication::quit();
}

void BatteryService::publishSnapshot()
{
	if (m_readyClients.isEmpty())
		return;

	QPointer<BatteryService> self(this);
	m_backend->readSnapshot([self](BatterySnapshot snapshot) {
		if (!self)
			return;
		QMetaObject::invokeMethod(self, [self, snapshot = std::move(snapshot)] {
			if (self)
				self->updateSnapshot(snapshot, true);
		}, Qt::QueuedConnection);
	});
}

void BatteryService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("battery")}
	});
}

void BatteryService::sendResponse(QLocalSocket* socket, const QString& id,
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

void BatteryService::updateSnapshot(BatterySnapshot snapshot, bool broadcast)
{
	if (!broadcast)
		return;

	const QJsonObject event{
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("battery.snapshot")},
		{QStringLiteral("data"), batterySnapshotToJson(snapshot)}
	};
	for (QLocalSocket* socket : m_readyClients)
		m_server.send(socket, event);
}
