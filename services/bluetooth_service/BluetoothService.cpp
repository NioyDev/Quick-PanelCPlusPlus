#include "BluetoothService.h"

#include "IpcProtocol.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QPointer>
#include <QRegularExpression>

Q_LOGGING_CATEGORY(bluetoothServiceLog, "quickpanel.bluetooth.service")

namespace {
QJsonObject snapshotToJson(const BluetoothSnapshot& snapshot)
{
	QJsonArray devices;
	for (const BluetoothDeviceInfo& device : snapshot.devices) {
		devices.append(QJsonObject{
			{QStringLiteral("mac"), device.mac},
			{QStringLiteral("name"), device.name},
			{QStringLiteral("connected"), device.connected}
		});
	}
	return {
		{QStringLiteral("available"), snapshot.available},
		{QStringLiteral("powered"), snapshot.powered},
		{QStringLiteral("devices"), devices},
		{QStringLiteral("reason"), snapshot.reason}
	};
}

bool isValidBluetoothAddress(const QString& address)
{
	static const QRegularExpression pattern(QStringLiteral("^(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$"));
	return pattern.match(address).hasMatch();
}
}

BluetoothService::BluetoothService(std::unique_ptr<IBluetoothBackend> backend, QObject* parent)
	: QObject(parent)
	, m_backend(std::move(backend))
{
	m_threadPool.setMaxThreadCount(1);
	connect(&m_server, &IpcServer::messageReceived, this, &BluetoothService::handleMessage);
	connect(&m_server, &IpcServer::clientDisconnected, this, &BluetoothService::handleDisconnect);
	connect(&m_server, &IpcServer::protocolError, this,
		[](QLocalSocket*, const QString& reason) {
			qCWarning(bluetoothServiceLog) << "Rejected invalid IPC frame:" << reason;
		});
	m_snapshotTimer.setInterval(2000);
	connect(&m_snapshotTimer, &QTimer::timeout, this, &BluetoothService::publishSnapshot);
}

BluetoothService::~BluetoothService()
{
	m_threadPool.waitForDone();
}

bool BluetoothService::start(const QString& pipeName, QString* error)
{
	if (!m_backend) {
		if (error)
			*error = QStringLiteral("Bluetooth backend factory returned null");
		return false;
	}
	if (!m_server.listen(pipeName, error))
		return false;
	m_snapshotTimer.start();
	return true;
}

void BluetoothService::handleMessage(QLocalSocket* socket, const QJsonObject& message)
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
		qCWarning(bluetoothServiceLog) << "Ignoring request before protocol handshake";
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

	if (method == QLatin1String("bluetooth.device.connect")
		|| method == QLatin1String("bluetooth.device.disconnect")) {
		const QString mac = params.value(QStringLiteral("mac")).toString();
		if (!isValidBluetoothAddress(mac)) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("mac must be a valid Bluetooth address")));
			return;
		}
		runOperation(socket, id, [method, mac](IBluetoothBackend& backend) {
			OperationResult result;
			result.success = method == QLatin1String("bluetooth.device.connect")
				? backend.connectDevice(mac) : backend.disconnectDevice(mac);
			result.snapshot = backend.readSnapshot();
			result.errorCode = QStringLiteral("OperationFailed");
			result.message = method == QLatin1String("bluetooth.device.connect")
				? QStringLiteral("Unable to connect Bluetooth device")
				: QStringLiteral("Unable to disconnect Bluetooth device");
			return result;
		});
		return;
	}

	if (method == QLatin1String("bluetooth.power.set")) {
		const QJsonValue enabled = params.value(QStringLiteral("enabled"));
		if (!enabled.isBool()) {
			sendResponse(socket, id, {}, IpcProtocol::makeError(
				QStringLiteral("InvalidArgument"), QStringLiteral("enabled must be a boolean")));
			return;
		}
		runOperation(socket, id, [enabled = enabled.toBool()](IBluetoothBackend& backend) {
			OperationResult result;
			result.success = backend.setPowered(enabled);
			result.snapshot = backend.readSnapshot();
			result.errorCode = QStringLiteral("OperationFailed");
			result.message = QStringLiteral("Unable to change Bluetooth power state");
			return result;
		});
		return;
	}

	if (method == QLatin1String("bluetooth.snapshot")) {
		runOperation(socket, id, [](IBluetoothBackend& backend) {
			OperationResult result;
			result.snapshot = backend.readSnapshot();
			return result;
		});
		return;
	}

	if (method == QLatin1String("bluetooth.settings.open")
		|| method == QLatin1String("bluetooth.adapter.restart")) {
		runOperation(socket, id, [method](IBluetoothBackend& backend) {
			OperationResult result;
			result.success = method == QLatin1String("bluetooth.settings.open")
				? backend.openBluetoothSettings() : backend.restartAdapter();
			result.snapshot = backend.readSnapshot();
			result.errorCode = QStringLiteral("OperationFailed");
			result.message = method == QLatin1String("bluetooth.settings.open")
				? QStringLiteral("Unable to open Bluetooth settings")
				: QStringLiteral("Unable to restart the Bluetooth adapter");
			return result;
		});
		return;
	}

	sendResponse(socket, id, {}, IpcProtocol::makeError(
		QStringLiteral("MethodNotFound"), QStringLiteral("Unknown Bluetooth method")));
}

void BluetoothService::handleDisconnect(QLocalSocket* socket)
{
	m_readyClients.remove(socket);
	if (m_readyClients.isEmpty())
		QCoreApplication::quit();
}

void BluetoothService::publishSnapshot()
{
	if (m_readyClients.isEmpty() || m_pendingBackendOperations > 0)
		return;
	runOperation(nullptr, {}, [](IBluetoothBackend& backend) {
		OperationResult result;
		result.snapshot = backend.readSnapshot();
		return result;
	});
}

void BluetoothService::runOperation(QLocalSocket* socket, const QString& id,
	std::function<OperationResult(IBluetoothBackend&)> operation)
{
	++m_pendingBackendOperations;
	QPointer<BluetoothService> self(this);
	QPointer<QLocalSocket> guardedSocket(socket);
	m_threadPool.start([self, guardedSocket, id, backend = m_backend.get(),
		operation = std::move(operation)]() mutable {
		if (!self)
			return;
		OperationResult result = operation(*backend);
		QMetaObject::invokeMethod(self, [self, guardedSocket, id, result = std::move(result)]() mutable {
			if (!self)
				return;
			--self->m_pendingBackendOperations;
			self->broadcastSnapshot(result.snapshot);
			if (!guardedSocket)
				return;
			if (result.success) {
				const QJsonObject snapshot = snapshotToJson(result.snapshot);
				if (id.isEmpty())
					return;
				self->sendResponse(guardedSocket, id, {
					{QStringLiteral("success"), true},
					{QStringLiteral("snapshot"), snapshot}
				});
			} else {
				QJsonObject error = IpcProtocol::makeError(
					result.errorCode.isEmpty() ? QStringLiteral("OperationFailed") : result.errorCode,
					result.message.isEmpty() ? QStringLiteral("Bluetooth operation failed") : result.message);
				error.insert(QStringLiteral("snapshot"), snapshotToJson(result.snapshot));
				self->sendResponse(guardedSocket, id, {}, error);
			}
		}, Qt::QueuedConnection);
	});
}

void BluetoothService::sendReady(QLocalSocket* socket)
{
	m_server.send(socket, {
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("ready")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version},
		{QStringLiteral("service"), QStringLiteral("bluetooth")}
	});
}

void BluetoothService::sendResponse(QLocalSocket* socket, const QString& id,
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

void BluetoothService::broadcastSnapshot(const BluetoothSnapshot& snapshot)
{
	const QJsonObject event{
		{QStringLiteral("type"), QStringLiteral("event")},
		{QStringLiteral("name"), QStringLiteral("bluetooth.snapshot")},
		{QStringLiteral("data"), snapshotToJson(snapshot)}
	};
	for (QLocalSocket* socket : m_readyClients)
		m_server.send(socket, event);
}
