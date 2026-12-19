#pragma once

#include "IControlBackend.h"
#include "IpcServer.h"

#include <QSet>
#include <QThreadPool>
#include <QTimer>

#include <functional>
#include <memory>

class QLocalSocket;

class ControlService final : public QObject {
	Q_OBJECT

public:
	explicit ControlService(std::unique_ptr<IControlBackend> backend, QObject* parent = nullptr);
	~ControlService() override;
	bool start(const QString& pipeName, QString* error = nullptr);

private slots:
	void handleMessage(QLocalSocket* socket, const QJsonObject& message);
	void handleDisconnect(QLocalSocket* socket);
	void pollSnapshot();

private:
	struct OperationResult {
		bool success = true;
		QString errorCode;
		QString message;
		ControlSnapshot snapshot;
	};

	void runOperation(QLocalSocket* socket, const QString& id,
		std::function<OperationResult(IControlBackend&)> operation);
	void sendReady(QLocalSocket* socket);
	void sendResponse(QLocalSocket* socket, const QString& id,
		const QJsonObject& result, const QJsonObject& error = {});
	void updateSnapshot(const ControlSnapshot& snapshot, bool force = false);
	void broadcastSnapshot(const ControlSnapshot& snapshot);
	void requestShutdown();
	void finishShutdownIfIdle();

	IpcServer m_server;
	std::unique_ptr<IControlBackend> m_backend;
	QSet<QLocalSocket*> m_readyClients;
	QThreadPool m_threadPool;
	QTimer m_snapshotTimer;
	ControlSnapshot m_snapshot;
	bool m_hasSnapshot = false;
	bool m_shutdownRequested = false;
	bool m_serverClosed = false;
	int m_pendingOperations = 0;
};
