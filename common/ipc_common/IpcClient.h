#pragma once

#include <QJsonObject>
#include <QLocalSocket>

class IpcClient final : public QObject {
	Q_OBJECT

public:
	explicit IpcClient(QObject* parent = nullptr);
	void connectToServer(const QString& name);
	void disconnectFromServer();
	bool isConnected() const;
	bool send(const QJsonObject& message);

signals:
	void connected();
	void disconnected();
	void messageReceived(const QJsonObject& message);
	void connectionError(const QString& reason);
	void protocolError(const QString& reason);

private slots:
	void readSocket();

private:
	QLocalSocket m_socket;
	QByteArray m_readBuffer;
};
