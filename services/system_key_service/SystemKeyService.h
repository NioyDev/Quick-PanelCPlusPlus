#pragma once

#include "ISystemKeyBackend.h"
#include "IpcServer.h"

#include <QSet>

#include <memory>

class QLocalSocket;

class SystemKeyService final : public QObject {
	Q_OBJECT

public:
	explicit SystemKeyService(std::unique_ptr<ISystemKeyBackend> backend,
		QObject* parent = nullptr);
	~SystemKeyService() override;
	bool start(const QString& pipeName, QString* error = nullptr);

private slots:
	void handleMessage(QLocalSocket* socket, const QJsonObject& message);
	void handleDisconnect(QLocalSocket* socket);

private:
	void sendReady(QLocalSocket* socket);
	void sendSnapshot(QLocalSocket* socket);
	void broadcastToggleRequested();
	void sendResponse(QLocalSocket* socket, const QString& id,
		const QJsonObject& result = {}, const QJsonObject& error = {});
	void requestShutdown();
	void finishShutdownIfIdle();

	IpcServer m_server;
	std::unique_ptr<ISystemKeyBackend> m_backend;
	QSet<QLocalSocket*> m_readyClients;
	bool m_shutdownRequested = false;
	bool m_serverClosed = false;
};
