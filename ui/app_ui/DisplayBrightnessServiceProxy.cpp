#include "DisplayBrightnessServiceProxy.h"

#include "IpcProtocol.h"

#include <QUuid>

#include <algorithm>

DisplayBrightnessServiceProxy::DisplayBrightnessServiceProxy(QObject* parent)
	: ISystemDisplayBrightness(parent)
{
	connect(&m_client, &IpcClient::connected, this, &DisplayBrightnessServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &DisplayBrightnessServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError, this, &DisplayBrightnessServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready = false;
		m_pendingRequests.clear();
		m_activeSetRequestId.clear();
		m_activeSetPercent = -1;
		m_queuedBrightnessPercent.reset();
		if (m_available) {
			m_available = false;
			m_brightness.reset();
			emit availabilityChanged(false, QStringLiteral("Display brightness service disconnected"));
		}
		emit disconnected();
	});
}

void DisplayBrightnessServiceProxy::connectToServer(const QString& pipeName)
{
	m_pipeName = pipeName;
	m_client.connectToServer(pipeName);
}

void DisplayBrightnessServiceProxy::disconnectFromServer()
{
	m_ready = false;
	m_client.disconnectFromServer();
}

void DisplayBrightnessServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool DisplayBrightnessServiceProxy::isConnected() const
{
	return m_ready && m_client.isConnected();
}

void DisplayBrightnessServiceProxy::setServiceState(ServiceState state, const QString& reason)
{
	emit serviceStateChanged(state, reason);
}

bool DisplayBrightnessServiceProxy::isAvailable() const
{
	return m_available;
}

std::optional<int> DisplayBrightnessServiceProxy::brightnessPercent() const
{
	return m_brightness;
}

bool DisplayBrightnessServiceProxy::setBrightnessPercent(int percent)
{
	if (!isConnected() || !m_available)
		return false;

	const int requestedPercent = std::clamp(percent, 0, 100);
	if (!m_activeSetRequestId.isEmpty()) {
		m_queuedBrightnessPercent = requestedPercent;
		return true;
	}
	return sendBrightnessSetRequest(requestedPercent);
}

void DisplayBrightnessServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("Display brightness service protocol version mismatch"));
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
		if (message.value(QStringLiteral("name")).toString()
			== QLatin1String("display_brightness.snapshot"))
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

	if (method == QLatin1String("display_brightness.set") && id == m_activeSetRequestId) {
		const int completedPercent = m_activeSetPercent;
		const std::optional<int> queuedPercent = m_queuedBrightnessPercent;
		m_queuedBrightnessPercent.reset();
		m_activeSetRequestId.clear();
		m_activeSetPercent = -1;

		if (message.value(QStringLiteral("error")).isObject()) {
			const QJsonObject error = message.value(QStringLiteral("error")).toObject();
			emit operationError(error.value(QStringLiteral("code")).toString(),
				error.value(QStringLiteral("message")).toString());
			if (queuedPercent && *queuedPercent != completedPercent)
				sendBrightnessSetRequest(*queuedPercent);
			return;
		}

		const QJsonObject result = message.value(QStringLiteral("result")).toObject();
		const QJsonObject snapshot = result.value(QStringLiteral("snapshot")).toObject();
		if (queuedPercent && snapshot.value(QStringLiteral("available")).toBool()
			&& snapshot.value(QStringLiteral("percent")).toInt(-1) != *queuedPercent) {
			sendBrightnessSetRequest(*queuedPercent);
			return;
		}
		applySnapshot(snapshot);
		return;
	}

	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		emit operationError(error.value(QStringLiteral("code")).toString(),
			error.value(QStringLiteral("message")).toString());
		return;
	}

	if (method == QLatin1String("display_brightness.snapshot"))
		applySnapshot(message.value(QStringLiteral("result")).toObject());
}

void DisplayBrightnessServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}

bool DisplayBrightnessServiceProxy::sendBrightnessSetRequest(int percent)
{
	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), QStringLiteral("display_brightness.set")},
			{QStringLiteral("params"), QJsonObject{{QStringLiteral("percent"), percent}}}
		})) {
		emit operationError(QStringLiteral("TransportError"),
			QStringLiteral("Could not send display brightness request to service"));
		return false;
	}
	m_pendingRequests.insert(id, QStringLiteral("display_brightness.set"));
	m_activeSetRequestId = id;
	m_activeSetPercent = percent;
	return true;
}

void DisplayBrightnessServiceProxy::applySnapshot(const QJsonObject& json)
{
	if (!m_activeSetRequestId.isEmpty())
		return;
	const QJsonValue availableValue = json.value(QStringLiteral("available"));
	const QJsonValue percentValue = json.value(QStringLiteral("percent"));
	const QJsonValue reasonValue = json.value(QStringLiteral("reason"));
	if (!availableValue.isBool() || !percentValue.isDouble() || !reasonValue.isString()
		|| percentValue.toDouble() < 0 || percentValue.toDouble() > 100
		|| percentValue.toDouble() != static_cast<int>(percentValue.toDouble())) {
		emit operationError(QStringLiteral("InvalidResponse"),
			QStringLiteral("Display brightness service returned an invalid snapshot"));
		return;
	}

	const bool available = availableValue.toBool();
	const int percent = static_cast<int>(percentValue.toDouble());
	const QString reason = reasonValue.toString();
	const bool availabilityChangedValue = !m_hasSnapshot || m_available != available;
	const bool brightnessChangedValue = available && (!m_brightness || *m_brightness != percent);
	m_hasSnapshot = true;
	m_available = available;
	m_brightness = available ? std::optional<int>(percent) : std::nullopt;
	if (availabilityChangedValue)
		emit availabilityChanged(available, reason);
	if (brightnessChangedValue)
		emit brightnessChanged(percent);
}
