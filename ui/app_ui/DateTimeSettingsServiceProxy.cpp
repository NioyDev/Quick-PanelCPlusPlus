#include "DateTimeSettingsServiceProxy.h"

#include "IpcProtocol.h"

#include <QUuid>

DateTimeSettingsServiceProxy::DateTimeSettingsServiceProxy(QObject* parent)
	: ISystemDateTimeSettingsLauncher(parent)
{
	connect(&m_client, &IpcClient::connected, this, &DateTimeSettingsServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &DateTimeSettingsServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError,
		this, &DateTimeSettingsServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready = false;
		const auto pendingIds = m_pendingRequests.keys();
		m_pendingRequests.clear();
		for (const QString& id : pendingIds)
			emit operationFinished(false, tr("Date/time settings service disconnected before replying"));
		emit disconnected();
	});
}

void DateTimeSettingsServiceProxy::connectToServer(const QString& pipeName)
{
	m_client.connectToServer(pipeName);
}

void DateTimeSettingsServiceProxy::disconnectFromServer()
{
	m_ready = false;
	m_client.disconnectFromServer();
}

void DateTimeSettingsServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool DateTimeSettingsServiceProxy::isConnected() const
{
	return m_ready && m_client.isConnected();
}

bool DateTimeSettingsServiceProxy::openDateTimeSettings()
{
	if (!isConnected())
		return false;

	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), QStringLiteral("datetime.settings.open")},
			{QStringLiteral("params"), QJsonObject{}}
		}))
		return false;

	m_pendingRequests.insert(id, QStringLiteral("datetime.settings.open"));
	return true;
}

void DateTimeSettingsServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("Date/time settings service protocol version mismatch"));
				disconnectFromServer();
				return;
			}
			m_ready = true;
			emit ready();
		} else if (name == QLatin1String("error")) {
			const QJsonObject error = message.value(QStringLiteral("error")).toObject();
			emit connectionError(error.value(QStringLiteral("message")).toString());
		}
		return;
	}

	if (type != QLatin1String("response"))
		return;
	const QString id = message.value(QStringLiteral("id")).toString();
	if (m_pendingRequests.remove(id) == 0)
		return;

	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		const QString code = error.value(QStringLiteral("code")).toString();
		const QString text = error.value(QStringLiteral("message")).toString();
		emit serviceError(code, text);
		emit operationFinished(false, text);
		return;
	}

	const QJsonValue opened = message.value(QStringLiteral("result")).toObject()
		.value(QStringLiteral("opened"));
	if (!opened.isBool() || !opened.toBool()) {
		const QString error = QStringLiteral("Date/time settings service returned an invalid response");
		emit serviceError(QStringLiteral("InvalidResponse"), error);
		emit operationFinished(false, error);
		return;
	}
	emit operationFinished(true, {});
}

void DateTimeSettingsServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}
