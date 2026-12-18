#include "IpcClient.h"

#include "IpcProtocol.h"

IpcClient::IpcClient(QObject* parent)
	: QObject(parent)
{
	connect(&m_socket, &QLocalSocket::connected, this, &IpcClient::connected);
	connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
		m_readBuffer.clear();
		emit disconnected();
	});
	connect(&m_socket, &QLocalSocket::readyRead, this, &IpcClient::readSocket);
	connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
		emit connectionError(m_socket.errorString());
	});
}

void IpcClient::connectToServer(const QString& name)
{
	if (m_socket.state() != QLocalSocket::UnconnectedState)
		m_socket.abort();
	m_readBuffer.clear();
	m_socket.connectToServer(name, QIODevice::ReadWrite);
}

void IpcClient::disconnectFromServer()
{
	m_socket.abort();
	m_readBuffer.clear();
}

bool IpcClient::isConnected() const
{
	return m_socket.state() == QLocalSocket::ConnectedState;
}

bool IpcClient::send(const QJsonObject& message)
{
	if (!isConnected())
		return false;
	const QByteArray frame = IpcProtocol::encodeFrame(message);
	return !frame.isEmpty() && m_socket.write(frame) == frame.size();
}

void IpcClient::readSocket()
{
	m_readBuffer.append(m_socket.readAll());
	while (!m_readBuffer.isEmpty()) {
		QJsonObject message;
		QString error;
		const auto status = IpcProtocol::takeFrame(m_readBuffer, message, &error);
		if (status == IpcProtocol::FrameStatus::Incomplete)
			return;
		if (status == IpcProtocol::FrameStatus::Invalid) {
			emit protocolError(error);
			m_socket.abort();
			return;
		}
		emit messageReceived(message);
	}
}
