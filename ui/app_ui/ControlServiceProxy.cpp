#include "ControlServiceProxy.h"

#include "IpcProtocol.h"

#include <QJsonObject>
#include <QMutexLocker>
#include <QUuid>

ControlServiceProxy::ControlServiceProxy(QObject* parent)
	: ISystemControl(parent)
{
	connect(&m_client, &IpcClient::connected, this, &ControlServiceProxy::sendHello);
	connect(&m_client, &IpcClient::messageReceived, this, &ControlServiceProxy::handleMessage);
	connect(&m_client, &IpcClient::connectionError, this, &ControlServiceProxy::connectionError);
	connect(&m_client, &IpcClient::disconnected, this, [this] {
		m_ready = false;
		m_pendingRequests.clear();
		bool hadVolume = false;
		{
			QMutexLocker lock(&m_snapshotMutex);
			hadVolume = m_hasSnapshot && m_snapshot.volumeAvailable;
			m_snapshot = {};
			m_hasSnapshot = false;
		}
		if (hadVolume)
			emit volumeChanged(0);
		emit mediaInfoChanged(MediaInfo{});
		emit disconnected();
	});
}

void ControlServiceProxy::connectToServer(const QString& pipeName)
{
	m_client.connectToServer(pipeName);
}

void ControlServiceProxy::disconnectFromServer()
{
	m_ready = false;
	m_client.disconnectFromServer();
}

void ControlServiceProxy::sendShutdown()
{
	if (m_client.isConnected()) {
		m_client.send({
			{QStringLiteral("type"), QStringLiteral("control")},
			{QStringLiteral("name"), QStringLiteral("shutdown")}
		});
	}
}

bool ControlServiceProxy::isConnected() const
{
	return m_ready && m_client.isConnected();
}

int ControlServiceProxy::getVolume()
{
	QMutexLocker lock(&m_snapshotMutex);
	return m_snapshot.volumeAvailable ? m_snapshot.volumePercent : 0;
}

void ControlServiceProxy::setVolume(int volumePercent)
{
	if (volumePercent < 0 || volumePercent > 100) {
		emit operationError(QStringLiteral("InvalidArgument"),
			QStringLiteral("Volume must be between 0 and 100"));
		return;
	}
	sendRequest(QStringLiteral("control.volume.set"), {
		{QStringLiteral("volumePercent"), volumePercent}
	});
}

MediaInfo ControlServiceProxy::getMediaInfo()
{
	QMutexLocker lock(&m_snapshotMutex);
	return m_snapshot.media;
}

void ControlServiceProxy::runPlayerctl(const QString& command)
{
	if (command != QLatin1String("previous") && command != QLatin1String("next")
		&& command != QLatin1String("play-pause")) {
		emit operationError(QStringLiteral("InvalidArgument"),
			QStringLiteral("Unsupported media command"));
		return;
	}
	sendRequest(QStringLiteral("control.media.command"), {
		{QStringLiteral("command"), command}
	});
}

void ControlServiceProxy::handleMessage(const QJsonObject& message)
{
	const QString type = message.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("control")) {
		const QString name = message.value(QStringLiteral("name")).toString();
		if (name == QLatin1String("ready")) {
			if (message.value(QStringLiteral("protocolVersion")).toInt(-1) != IpcProtocol::Version) {
				emit connectionError(QStringLiteral("Control service protocol version mismatch"));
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

	if (type == QLatin1String("event")) {
		if (message.value(QStringLiteral("name")).toString() == QLatin1String("control.snapshot"))
			applySnapshot(message.value(QStringLiteral("data")).toObject());
		return;
	}

	if (type != QLatin1String("response"))
		return;
	const QString id = message.value(QStringLiteral("id")).toString();
	if (m_pendingRequests.remove(id) == 0)
		return;

	if (message.value(QStringLiteral("error")).isObject()) {
		const QJsonObject error = message.value(QStringLiteral("error")).toObject();
		if (error.value(QStringLiteral("snapshot")).isObject())
			applySnapshot(error.value(QStringLiteral("snapshot")).toObject());
		emit operationError(error.value(QStringLiteral("code")).toString(),
			error.value(QStringLiteral("message")).toString());
		return;
	}

	const QJsonObject result = message.value(QStringLiteral("result")).toObject();
	if (result.value(QStringLiteral("snapshot")).isObject())
		applySnapshot(result.value(QStringLiteral("snapshot")).toObject());
}

void ControlServiceProxy::sendHello()
{
	m_client.send({
		{QStringLiteral("type"), QStringLiteral("control")},
		{QStringLiteral("name"), QStringLiteral("hello")},
		{QStringLiteral("protocolVersion"), IpcProtocol::Version}
	});
}

bool ControlServiceProxy::sendRequest(const QString& method, const QJsonObject& params)
{
	if (!isConnected()) {
		emit operationError(QStringLiteral("Unavailable"),
			QStringLiteral("Control service is not connected"));
		return false;
	}
	const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	if (!m_client.send({
			{QStringLiteral("id"), id},
			{QStringLiteral("type"), QStringLiteral("request")},
			{QStringLiteral("method"), method},
			{QStringLiteral("params"), params}
		})) {
		emit operationError(QStringLiteral("TransportError"),
			QStringLiteral("Could not send request to control service"));
		return false;
	}
	m_pendingRequests.insert(id, method);
	return true;
}

void ControlServiceProxy::applySnapshot(const QJsonObject& json)
{
	const QJsonValue volumeAvailableValue = json.value(QStringLiteral("volumeAvailable"));
	const QJsonValue volumeValue = json.value(QStringLiteral("volumePercent"));
	const QJsonValue volumeReasonValue = json.value(QStringLiteral("volumeReason"));
	const QJsonValue mediaValue = json.value(QStringLiteral("media"));
	if (!volumeAvailableValue.isBool() || !volumeValue.isDouble()
		|| volumeValue.toDouble() < 0 || volumeValue.toDouble() > 100
		|| volumeValue.toDouble() != static_cast<int>(volumeValue.toDouble())
		|| !volumeReasonValue.isString() || !mediaValue.isObject()) {
		emit operationError(QStringLiteral("InvalidResponse"),
			QStringLiteral("Control service returned an invalid snapshot"));
		return;
	}

	const QJsonObject mediaJson = mediaValue.toObject();
	if (!mediaJson.value(QStringLiteral("title")).isString()
		|| !mediaJson.value(QStringLiteral("artist")).isString()
		|| !mediaJson.value(QStringLiteral("artPath")).isString()
		|| !mediaJson.value(QStringLiteral("isPlaying")).isBool()
		|| !mediaJson.value(QStringLiteral("sessionActive")).isBool()) {
		emit operationError(QStringLiteral("InvalidResponse"),
			QStringLiteral("Control service returned invalid media state"));
		return;
	}

	ControlSnapshot snapshot;
	snapshot.volumeAvailable = volumeAvailableValue.toBool();
	snapshot.volumePercent = static_cast<int>(volumeValue.toDouble());
	snapshot.volumeReason = volumeReasonValue.toString();
	snapshot.media.title = mediaJson.value(QStringLiteral("title")).toString();
	snapshot.media.artist = mediaJson.value(QStringLiteral("artist")).toString();
	snapshot.media.artPath = mediaJson.value(QStringLiteral("artPath")).toString();
	snapshot.media.isPlaying = mediaJson.value(QStringLiteral("isPlaying")).toBool();
	snapshot.media.sessionActive = mediaJson.value(QStringLiteral("sessionActive")).toBool();

	bool volumeChangedValue = false;
	bool availabilityChangedValue = false;
	bool mediaChangedValue = false;
	{
		QMutexLocker lock(&m_snapshotMutex);
		volumeChangedValue = !m_hasSnapshot || m_snapshot.volumeAvailable != snapshot.volumeAvailable
			|| (snapshot.volumeAvailable && m_snapshot.volumePercent != snapshot.volumePercent);
		availabilityChangedValue = !m_hasSnapshot || m_snapshot.volumeAvailable != snapshot.volumeAvailable
			|| m_snapshot.volumeReason != snapshot.volumeReason;
		mediaChangedValue = !m_hasSnapshot || m_snapshot.media.title != snapshot.media.title
			|| m_snapshot.media.artist != snapshot.media.artist
			|| m_snapshot.media.artPath != snapshot.media.artPath
			|| m_snapshot.media.isPlaying != snapshot.media.isPlaying
			|| m_snapshot.media.sessionActive != snapshot.media.sessionActive;
		m_snapshot = snapshot;
		m_hasSnapshot = true;
	}
	if (volumeChangedValue)
		emit volumeChanged(snapshot.volumeAvailable ? snapshot.volumePercent : 0);
	if (mediaChangedValue)
		emit mediaInfoChanged(snapshot.media);
	if (availabilityChangedValue)
		emit availabilityChanged(snapshot.volumeAvailable, snapshot.volumeReason);
}
