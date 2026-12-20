#pragma once

#include "IDateTimeSettingsBackend.h"
#include "IpcServer.h"

#include <QPointer>
#include <QSet>
#include <QThreadPool>

#include <memory>

class QLocalSocket;

class DateTimeSettingsService final : public QObject {
	Q_OBJECT

public:
	explicit DateTimeSettingsService(std::unique_ptr<IDateTimeSettingsBackend> backend,
		QObject* parent = nullptr);
	~DateTimeSettingsService() override;
	bool start(const QString& pipeName, QString* error = nullptr);

private slots:
	void handleMessage(QLocalSocket* socket, const QJsonObject& message);
	void handleDisconnect(QLocalSocket* socket);

private:
	void sendReady(QLocalSocket* socket);
	void sendResponse(QLocalSocket* socket, const QString& id,
		bool success, const QString& error = {});
	void requestShutdown();
	void finishShutdownIfIdle();

	IpcServer m_server;
	std::unique_ptr<IDateTimeSettingsBackend> m_backend;
	QSet<QLocalSocket*> m_readyClients;
	QThreadPool m_threadPool;
	int m_pendingOperations = 0;
	bool m_shutdownRequested = false;
	bool m_serverClosed = false;
};
