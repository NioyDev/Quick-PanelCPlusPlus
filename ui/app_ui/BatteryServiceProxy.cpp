#include "BatteryServiceProxy.h"

#include "BatteryJson.h"
#include "IpcProtocol.h"

#include <QUuid>

BatteryServiceProxy::BatteryServiceProxy(QObject* parent)
	: ISystemBattery(parent)
{
	connect(&m_client, &IpcClient::connected, this, &BatteryServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &BatteryServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError, this, &BatteryServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready = false;
		emit disconnected();
	});
}

void BatteryServiceProxy::connectToServer(const QString& pipeName)
{
	m_pipeName = pipeName;
	m_client.connectToServer(pipeName);
}

void BatteryServiceProxy::disconnectFromServer()
{
	m_ready = false;
	m_client.disconnectFromServer();
}

void BatteryServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool BatteryServiceProxy::isConnected() const
{
	return m_ready && m_client.isConnected();
}

void BatteryServiceProxy::setServiceState(ServiceState state, const QString& reason)
{
	emit serviceStateChanged(state, reason);
}

BatteryInfo BatteryServiceProxy::readBattery()
{
	return m_battery;
}

QList<PowerProfile> BatteryServiceProxy::availableProfiles()
{
	return m_profiles;
}

std::optional<PowerProfile> BatteryServiceProxy::currentProfile()
{
	return m_currentProfile;
}

bool BatteryServiceProxy::setProfile(PowerProfile profile)
{
	if (!isConnected() || !m_profiles.contains(profile))
		return false;
	return sendRequest(QStringLiteral("battery.profile.set"), {
		{QStringLiteral("profile"), powerProfileName(profile)}
	});
}

void BatteryServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("Battery service protocol version mismatch"));
				disconnectFromServer();
				return;
			}
			m_ready = true;
			emit serviceStateChanged(ServiceState::Connected, {});
			emit ready();
		} else if (name == QLatin1String("error")) {
			const QJsonObject error = message.value(QStringLiteral("error")).toObject();
			emit connectionError(error.value(QStringLiteral("message")).toString());
		}
		return;
	}

	if (type == QLatin1String("event")) {
		if (message.value(QStringLiteral("name")).toString() == QLatin1String("battery.snapshot"))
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

	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		emit operationError(error.value(QStringLiteral("code")).toString(),
			error.value(QStringLiteral("message")).toString());
		return;
	}

	const QJsonObject result = message.value(QStringLiteral("result")).toObject();
	if (method == QLatin1String("battery.snapshot")) {
		applySnapshot(result);
	} else if (method == QLatin1String("battery.profile.set")) {
		applySnapshot(result.value(QStringLiteral("snapshot")).toObject());
	}
}

void BatteryServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}

bool BatteryServiceProxy::sendRequest(const QString& method, const QJsonObject& params)
{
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

void BatteryServiceProxy::applySnapshot(const QJsonObject& json)
{
	BatterySnapshot snapshot;
	if (!batterySnapshotFromJson(json, snapshot)) {
		emit operationError(QStringLiteral("InvalidResponse"),
			QStringLiteral("Battery service returned an invalid snapshot"));
		return;
	}

	m_battery = snapshot.battery;
	m_profiles = snapshot.availableProfiles;
	m_currentProfile = snapshot.currentProfile;
	if (m_available != snapshot.available) {
		m_available = snapshot.available;
		emit availabilityChanged(m_available, snapshot.reason);
	} else if (!m_available && !snapshot.reason.isEmpty()) {
		emit availabilityChanged(false, snapshot.reason);
	}
	emit batteryInfoChanged(m_battery);
}
