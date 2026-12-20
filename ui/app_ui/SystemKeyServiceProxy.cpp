#include "SystemKeyServiceProxy.h"

#include "IpcProtocol.h"

#include <QJsonArray>
#include <QUuid>

SystemKeyServiceProxy::SystemKeyServiceProxy(QObject* parent)
	: ISystemKey(parent)
{
	connect(&m_client, &IpcClient::connected, this, &SystemKeyServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &SystemKeyServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError,
		this, &SystemKeyServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready = false;
		m_hasSnapshot = false;
		m_snapshotRequested = true;
		const auto pending = m_pendingRequests;
		m_pendingRequests.clear();
		for (auto it = pending.cbegin(); it != pending.cend(); ++it)
			emit operationFailed(it.value().method, QStringLiteral("Disconnected"),
				QStringLiteral("System Key service disconnected before replying"));
		if (m_toggleAvailable) {
			m_toggleAvailable = false;
			emit availabilityChanged(false, QStringLiteral("System Key service disconnected"));
		}
		emit disconnected();
	});
}

void SystemKeyServiceProxy::connectToServer(const QString& pipeName)
{
	m_client.connectToServer(pipeName);
}

void SystemKeyServiceProxy::disconnectFromServer()
{
	m_ready = false;
	m_client.disconnectFromServer();
}

void SystemKeyServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool SystemKeyServiceProxy::isConnected() const
{
	return m_ready && m_client.isConnected();
}

void SystemKeyServiceProxy::requestSnapshot()
{
	m_snapshotRequested = true;
	if (isConnected() && sendRequest(QStringLiteral("system_key.snapshot")))
		m_snapshotRequested = false;
}

void SystemKeyServiceProxy::setKeyRepeatEnabled(bool enabled)
{
	sendRequest(QStringLiteral("system_key.repeat.enabled.set"), {
		{QStringLiteral("enabled"), enabled}
	}, enabled ? QStringLiteral("true") : QStringLiteral("false"));
}

void SystemKeyServiceProxy::setKeyRepeatDelay(int delayMs)
{
	sendRequest(QStringLiteral("system_key.repeat.delay.set"), {
		{QStringLiteral("delayMs"), delayMs}
	}, QString::number(delayMs));
}

void SystemKeyServiceProxy::setKeyRepeatRate(int rate)
{
	sendRequest(QStringLiteral("system_key.repeat.rate.set"), {
		{QStringLiteral("rate"), rate}
	}, QString::number(rate));
}

void SystemKeyServiceProxy::setLayout(const QString& layoutId)
{
	sendRequest(QStringLiteral("system_key.layout.set"), {
		{QStringLiteral("layoutId"), layoutId}
	}, layoutId);
}

void SystemKeyServiceProxy::addShortcut(const ShortcutItem& item)
{
	sendRequest(QStringLiteral("system_key.shortcut.add"), {
		{QStringLiteral("shortcut"), QJsonObject{
			{QStringLiteral("displayKey"), item.displayKey},
			{QStringLiteral("rawKey"), item.rawKey},
			{QStringLiteral("command"), item.command},
			{QStringLiteral("description"), item.description}
		}}
	}, item.rawKey);
}

void SystemKeyServiceProxy::removeShortcut(const QString& rawKey)
{
	sendRequest(QStringLiteral("system_key.shortcut.remove"), {
		{QStringLiteral("rawKey"), rawKey}
	}, rawKey);
}

void SystemKeyServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("System Key service protocol version mismatch"));
				disconnectFromServer();
				return;
			}
			m_ready = true;
			emit ready();
			if (m_snapshotRequested)
				requestSnapshot();
		} else if (name == QLatin1String("error")) {
			const QJsonObject error = message.value(QStringLiteral("error")).toObject();
			emit connectionError(error.value(QStringLiteral("message")).toString());
		}
		return;
	}

	if (type == QLatin1String("event")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("system_key.snapshot")) {
			applySnapshot(message.value(QStringLiteral("data")).toObject());
		} else if (name == QLatin1String("system_key.toggle_requested")) {
			emit toggleRequested();
		} else if (name == QLatin1String("system_key.unavailable")) {
			const QJsonObject data = message.value(QStringLiteral("data")).toObject();
			const QString reason = data.value(QStringLiteral("message")).toString();
			m_toggleAvailable = false;
			emit availabilityChanged(false, reason);
			emit operationFailed(QStringLiteral("system_key.snapshot"),
				data.value(QStringLiteral("code")).toString(), reason);
		}
		return;
	}

	if (type != QLatin1String("response"))
		return;
	const QString id = message.value(QStringLiteral("id")).toString();
	const auto pendingIt = m_pendingRequests.find(id);
	if (pendingIt == m_pendingRequests.end())
		return;
	const PendingRequest pending = pendingIt.value();
	m_pendingRequests.erase(pendingIt);

	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		const QString code = error.value(QStringLiteral("code")).toString();
		const QString text = error.value(QStringLiteral("message")).toString();
		if (code == QLatin1String("Unavailable"))
			emit availabilityChanged(false, text);
		emit operationFailed(pending.method, code, text);
		return;
	}

	const QJsonObject result = message.value(QStringLiteral("result")).toObject();
	if (result.value(QStringLiteral("snapshot")).isObject())
		applySnapshot(result.value(QStringLiteral("snapshot")).toObject());
	if (pending.method != QLatin1String("system_key.snapshot"))
		emit operationSucceeded(pending.method, result.value(QStringLiteral("subject")).toString(pending.subject));
}

void SystemKeyServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}

bool SystemKeyServiceProxy::sendRequest(const QString& method, const QJsonObject& params,
	const QString& subject)
{
	if (!isConnected()) {
		emit operationFailed(method, QStringLiteral("Unavailable"),
			QStringLiteral("System Key service is not connected"));
		return false;
	}
	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), method},
			{QStringLiteral("params"), params}
		})) {
		emit operationFailed(method, QStringLiteral("TransportError"),
			QStringLiteral("Could not send request to System Key service"));
		return false;
	}
	m_pendingRequests.insert(id, {method, subject});
	return true;
}

void SystemKeyServiceProxy::applySnapshot(const QJsonObject& json)
{
	const QJsonValue enabled = json.value(QStringLiteral("repeatEnabled"));
	const QJsonValue delay = json.value(QStringLiteral("repeatDelayMs"));
	const QJsonValue rate = json.value(QStringLiteral("repeatRate"));
	const QJsonValue layout = json.value(QStringLiteral("currentLayout"));
	const QJsonValue reserved = json.value(QStringLiteral("reservedToggleShortcut"));
	const QJsonValue repeatSupported = json.value(QStringLiteral("repeatToggleSupported"));
	const QJsonValue toggleAvailable = json.value(QStringLiteral("toggleAvailable"));
	const QJsonValue toggleReason = json.value(QStringLiteral("toggleUnavailableReason"));
	const QJsonValue shortcutsValue = json.value(QStringLiteral("shortcuts"));
	if (!enabled.isBool() || !delay.isDouble() || delay.toDouble() < 0 || delay.toDouble() > 1000
		|| delay.toDouble() != static_cast<int>(delay.toDouble())
		|| !rate.isDouble() || rate.toDouble() < 1 || rate.toDouble() > 100
		|| rate.toDouble() != static_cast<int>(rate.toDouble())
		|| !layout.isString() || !reserved.isString() || !repeatSupported.isBool()
		|| !toggleAvailable.isBool() || !toggleReason.isString() || !shortcutsValue.isArray()) {
		emit operationFailed(QStringLiteral("system_key.snapshot"), QStringLiteral("InvalidResponse"),
			QStringLiteral("System Key service returned an invalid snapshot"));
		return;
	}

	SystemKeySnapshot snapshot;
	snapshot.repeatEnabled = enabled.toBool();
	snapshot.repeatDelayMs = static_cast<int>(delay.toDouble());
	snapshot.repeatRate = static_cast<int>(rate.toDouble());
	snapshot.currentLayout = layout.toString();
	snapshot.reservedToggleShortcut = reserved.toString();
	snapshot.repeatToggleSupported = repeatSupported.toBool();
	snapshot.toggleAvailable = toggleAvailable.toBool();
	snapshot.toggleUnavailableReason = toggleReason.toString();
	const QJsonArray shortcuts = shortcutsValue.toArray();
	for (const QJsonValue& value : shortcuts) {
		if (!value.isObject()) {
			emit operationFailed(QStringLiteral("system_key.snapshot"), QStringLiteral("InvalidResponse"),
				QStringLiteral("System Key service returned an invalid shortcut"));
			return;
		}
		const QJsonObject object = value.toObject();
		if (!object.value(QStringLiteral("displayKey")).isString()
			|| !object.value(QStringLiteral("rawKey")).isString()
			|| !object.value(QStringLiteral("command")).isString()
			|| !object.value(QStringLiteral("description")).isString()) {
			emit operationFailed(QStringLiteral("system_key.snapshot"), QStringLiteral("InvalidResponse"),
				QStringLiteral("System Key service returned malformed shortcut data"));
			return;
		}
		snapshot.shortcuts.append({
			object.value(QStringLiteral("displayKey")).toString(),
			object.value(QStringLiteral("rawKey")).toString(),
			object.value(QStringLiteral("command")).toString(),
			object.value(QStringLiteral("description")).toString()
		});
	}

	const bool availabilityChangedValue = !m_hasSnapshot || m_toggleAvailable != snapshot.toggleAvailable;
	m_hasSnapshot = true;
	m_toggleAvailable = snapshot.toggleAvailable;
	if (availabilityChangedValue || !snapshot.toggleAvailable)
		emit availabilityChanged(snapshot.toggleAvailable, snapshot.toggleUnavailableReason);
	emit snapshotChanged(snapshot);
}
