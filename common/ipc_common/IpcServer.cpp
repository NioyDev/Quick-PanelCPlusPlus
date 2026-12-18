#include "IpcServer.h"

#include "IpcProtocol.h"

IpcServer::IpcServer(QObject* parent)
	: QObject(parent)
{
	connect(&m_server, &QLocalServer::newConnection,
		this, &IpcServer::acceptConnections);
}

bool IpcServer::listen(const QString& name, QString* error)
{
	if (m_server.isListening())
		close();

	QLocalServer::removeServer(name);
	if (m_server.listen(name))
		return true;

	if (error)
		*error = m_server.errorString();
	return false;
}

void IpcServer::close()
{
	m_server.close();
	const auto sockets = m_readBuffers.keys();
	for (QLocalSocket* socket : sockets) {
		if (socket)
			socket->abort();
	}
	m_readBuffers.clear();
}

bool IpcServer::send(QLocalSocket* socket, const QJsonObject& message)
{
	if (!socket || socket->state() != QLocalSocket::ConnectedState)
		return false;

	const QByteArray frame = IpcProtocol::encodeFrame(message);
	return !frame.isEmpty() && socket->write(frame) == frame.size();
}

void IpcServer::broadcast(const QJsonObject& message)
{
	const auto sockets = m_readBuffers.keys();
	for (QLocalSocket* socket : sockets)
		send(socket, message);
}

QString IpcServer::serverName() const
{
	return m_server.serverName();
}

void IpcServer::acceptConnections()
{
	while (m_server.hasPendingConnections()) {
		QLocalSocket* socket = m_server.nextPendingConnection();
		if (!socket)
			continue;
		m_readBuffers.insert(socket, {});
		connect(socket, &QLocalSocket::readyRead, this, &IpcServer::readSocket);
		connect(socket, &QLocalSocket::disconnected, this, &IpcServer::removeSocket);
		emit clientConnected(socket);
	}
}

void IpcServer::readSocket()
{
	auto* socket = qobject_cast<QLocalSocket*>(sender());
	if (!socket || !m_readBuffers.contains(socket))
		return;

	QByteArray& buffer = m_readBuffers[socket];
	buffer.append(socket->readAll());
	while (!buffer.isEmpty()) {
		QJsonObject message;
		QString error;
		const auto status = IpcProtocol::takeFrame(buffer, message, &error);
		if (status == IpcProtocol::FrameStatus::Incomplete)
			return;
		if (status == IpcProtocol::FrameStatus::Invalid) {
			emit protocolError(socket, error);
			socket->abort();
			return;
		}
		emit messageReceived(socket, message);
	}
}

void IpcServer::removeSocket()
{
	auto* socket = qobject_cast<QLocalSocket*>(sender());
	if (!socket)
		return;
	m_readBuffers.remove(socket);
	emit clientDisconnected(socket);
	socket->deleteLater();
}
