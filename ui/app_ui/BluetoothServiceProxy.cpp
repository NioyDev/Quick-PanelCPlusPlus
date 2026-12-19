#include "BluetoothServiceProxy.h"

#include "IpcProtocol.h"

#include <QJsonArray>
#include <QMetaObject>
#include <QUuid>

BluetoothServiceProxy::BluetoothServiceProxy(QObject* parent)
	: QObject(parent)
{
	connect(&m_client, &IpcClient::connected, this, &BluetoothServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &BluetoothServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError, this, &BluetoothServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready.store(false);
		m_pendingRequests.clear();
		const auto pendingCallbacks = std::move(m_pendingPowerChanges);
		m_pendingPowerChanges.clear();
		{
			QMutexLocker lock(&m_snapshotMutex);
			m_snapshot = {};
			m_hasSnapshot = false;
		}
		for (const PowerChangeCallback& callback : pendingCallbacks) {
			if (callback)
				callback(false, false);
		}
		emit availabilityChanged(false, QStringLiteral("Bluetooth service disconnected"));
		emit disconnected();
	});
}

void BluetoothServiceProxy::connectToServer(const QString& pipeName)
{
	m_pipeName = pipeName;
	m_client.connectToServer(pipeName);
}

void BluetoothServiceProxy::disconnectFromServer()
{
	m_ready.store(false);
	m_client.disconnectFromServer();
}

void BluetoothServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool BluetoothServiceProxy::isConnected() const
{
	return m_ready.load();
}

void BluetoothServiceProxy::setServiceState(ServiceState state, const QString& reason)
{
	emit serviceStateChanged(state, reason);
}

bool BluetoothServiceProxy::isPowered()
{
	QMutexLocker lock(&m_snapshotMutex);
	return m_snapshot.available && m_snapshot.powered;
}

bool BluetoothServiceProxy::setPowered(bool enabled)
{
	return queueRequest(QStringLiteral("bluetooth.power.set"), {
		{QStringLiteral("enabled"), enabled}
	});
}

bool BluetoothServiceProxy::setPoweredAsync(bool enabled, PowerChangeCallback callback)
{
	return QMetaObject::invokeMethod(this, [this, enabled, callback = std::move(callback)]() mutable {
		sendPowerRequest(enabled, std::move(callback));
	}, Qt::QueuedConnection);
}

QList<BluetoothDeviceInfo> BluetoothServiceProxy::knownDevices()
{
	QMutexLocker lock(&m_snapshotMutex);
	return m_snapshot.devices;
}

bool BluetoothServiceProxy::connectDevice(const QString& mac)
{
	return queueRequest(QStringLiteral("bluetooth.device.connect"), {
		{QStringLiteral("mac"), mac}
	});
}

bool BluetoothServiceProxy::disconnectDevice(const QString& mac)
{
	return queueRequest(QStringLiteral("bluetooth.device.disconnect"), {
		{QStringLiteral("mac"), mac}
	});
}

bool BluetoothServiceProxy::openBluetoothSettings()
{
	return queueRequest(QStringLiteral("bluetooth.settings.open"));
}

bool BluetoothServiceProxy::restartAdapter()
{
	return queueRequest(QStringLiteral("bluetooth.adapter.restart"));
}

void BluetoothServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("Bluetooth service protocol version mismatch"));
				disconnectFromServer();
				return;
			}
			m_ready.store(true);
			emit serviceStateChanged(ServiceState::Connected, {});
			emit ready();
		} else if (name == QLatin1String("error")) {
			const QJsonObject error = message.value(QStringLiteral("error")).toObject();
			emit connectionError(error.value(QStringLiteral("message")).toString());
		}
		return;
	}

	if (type == QLatin1String("event")) {
		if (message.value(QStringLiteral("name")).toString() == QLatin1String("bluetooth.snapshot"))
			applySnapshot(message.value(QStringLiteral("data")).toObject());
		return;
	}

	if (type != QLatin1String("response"))
		return;

	const QString id = message.value(QStringLiteral("id")).toString();
	const auto pending = m_pendingRequests.find(id);
	if (pending == m_pendingRequests.end())
		return;
	const QString method = pending.value();
	m_pendingRequests.erase(pending);

	const PowerChangeCallback powerCallback = m_pendingPowerChanges.take(id);
	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		if (error.value(QStringLiteral("snapshot")).isObject())
			applySnapshot(error.value(QStringLiteral("snapshot")).toObject());
		if (powerCallback)
			powerCallback(false, isPowered());
		emit operationError(error.value(QStringLiteral("code")).toString(),
			error.value(QStringLiteral("message")).toString());
		return;
	}

	const QJsonObject result = message.value(QStringLiteral("result")).toObject();
	if (result.value(QStringLiteral("snapshot")).isObject())
		applySnapshot(result.value(QStringLiteral("snapshot")).toObject());
	else if (method == QLatin1String("bluetooth.snapshot"))
		applySnapshot(result);
	if (powerCallback)
		powerCallback(result.value(QStringLiteral("success")).toBool(), isPowered());
}

void BluetoothServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}

bool BluetoothServiceProxy::sendRequest(const QString& method, const QJsonObject& params)
{
	if (!m_ready.load())
		return false;
	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), method},
			{QStringLiteral("params"), params}
		}))
		return false;
	m_pendingRequests.insert(id, method);
	return true;
}

bool BluetoothServiceProxy::queueRequest(const QString& method, const QJsonObject& params)
{
	if (!m_ready.load())
		return false;
	return QMetaObject::invokeMethod(this, [this, method, params] {
		if (!sendRequest(method, params))
			emit operationError(QStringLiteral("TransportError"),
				QStringLiteral("Could not send request to Bluetooth service"));
	}, Qt::QueuedConnection);
}

void BluetoothServiceProxy::sendPowerRequest(bool enabled, PowerChangeCallback callback)
{
	if (!m_ready.load()) {
		if (callback)
			callback(false, isPowered());
		return;
	}

	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), QStringLiteral("bluetooth.power.set")},
			{QStringLiteral("params"), QJsonObject{{QStringLiteral("enabled"), enabled}}}
		})) {
		if (callback)
			callback(false, isPowered());
		emit operationError(QStringLiteral("TransportError"),
			QStringLiteral("Could not send power request to Bluetooth service"));
		return;
	}
	m_pendingRequests.insert(id, QStringLiteral("bluetooth.power.set"));
	m_pendingPowerChanges.insert(id, std::move(callback));
}

void BluetoothServiceProxy::applySnapshot(const QJsonObject& json)
{
	const QJsonValue availableValue = json.value(QStringLiteral("available"));
	const QJsonValue poweredValue = json.value(QStringLiteral("powered"));
	const QJsonValue devicesValue = json.value(QStringLiteral("devices"));
	const QJsonValue reasonValue = json.value(QStringLiteral("reason"));
	if (!availableValue.isBool() || !poweredValue.isBool() || !devicesValue.isArray()
		|| !reasonValue.isString()) {
		emit operationError(QStringLiteral("InvalidResponse"),
			QStringLiteral("Bluetooth service returned an invalid snapshot"));
		return;
	}

	BluetoothSnapshot snapshot;
	snapshot.available = availableValue.toBool();
	snapshot.powered = poweredValue.toBool();
	snapshot.reason = reasonValue.toString();
	for (const QJsonValue& value : devicesValue.toArray()) {
		if (!value.isObject()) {
			emit operationError(QStringLiteral("InvalidResponse"),
				QStringLiteral("Bluetooth service returned an invalid device entry"));
			return;
		}
		const QJsonObject deviceJson = value.toObject();
		if (!deviceJson.value(QStringLiteral("mac")).isString()
			|| !deviceJson.value(QStringLiteral("name")).isString()
			|| !deviceJson.value(QStringLiteral("connected")).isBool()) {
			emit operationError(QStringLiteral("InvalidResponse"),
				QStringLiteral("Bluetooth service returned an invalid device entry"));
			return;
		}
		BluetoothDeviceInfo device;
		device.mac = deviceJson.value(QStringLiteral("mac")).toString();
		device.name = deviceJson.value(QStringLiteral("name")).toString();
		device.connected = deviceJson.value(QStringLiteral("connected")).toBool();
		snapshot.devices.append(std::move(device));
	}

	bool availabilityChangedValue = false;
	{
		QMutexLocker lock(&m_snapshotMutex);
		availabilityChangedValue = !m_hasSnapshot || m_snapshot.available != snapshot.available
			|| m_snapshot.reason != snapshot.reason;
		m_snapshot = std::move(snapshot);
		m_hasSnapshot = true;
	}
	if (availabilityChangedValue)
		emit availabilityChanged(availableValue.toBool(), reasonValue.toString());
}
