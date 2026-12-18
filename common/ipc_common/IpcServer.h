#pragma once

#include <QHash>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>

class IpcServer final : public QObject {
	Q_OBJECT

public:
	explicit IpcServer(QObject* parent = nullptr);
	bool listen(const QString& name, QString* error = nullptr);
	void close();
	bool send(QLocalSocket* socket, const QJsonObject& message);
	void broadcast(const QJsonObject& message);
	QString serverName() const;

signals:
	void clientConnected(QLocalSocket* socket);
	void clientDisconnected(QLocalSocket* socket);
	void messageReceived(QLocalSocket* socket, const QJsonObject& message);
	void protocolError(QLocalSocket* socket, const QString& reason);

private slots:
	void acceptConnections();
	void readSocket();
	void removeSocket();

private:
	QLocalServer m_server;
	QHash<QLocalSocket*, QByteArray> m_readBuffers;
};
