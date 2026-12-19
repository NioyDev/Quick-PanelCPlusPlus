#pragma once

#include "IBluetoothBackend.h"
#include "IpcServer.h"

#include <QSet>
#include <QThreadPool>
#include <QTimer>

#include <functional>
#include <memory>

class QLocalSocket;

class BluetoothService final : public QObject {
	Q_OBJECT

public:
	explicit BluetoothService(std::unique_ptr<IBluetoothBackend> backend, QObject* parent = nullptr);
	~BluetoothService() override;
	bool start(const QString& pipeName, QString* error = nullptr);

private slots:
	void handleMessage(QLocalSocket* socket, const QJsonObject& message);
	void handleDisconnect(QLocalSocket* socket);
	void publishSnapshot();

private:
	struct OperationResult {
		bool success = true;
		QString errorCode;
		QString message;
		BluetoothSnapshot snapshot;
	};

	void runOperation(QLocalSocket* socket, const QString& id,
		std::function<OperationResult(IBluetoothBackend&)> operation);
	void sendReady(QLocalSocket* socket);
	void sendResponse(QLocalSocket* socket, const QString& id,
		const QJsonObject& result, const QJsonObject& error = {});
	void broadcastSnapshot(const BluetoothSnapshot& snapshot);

	IpcServer m_server;
	std::unique_ptr<IBluetoothBackend> m_backend;
	QSet<QLocalSocket*> m_readyClients;
	QThreadPool m_threadPool;
	QTimer m_snapshotTimer;
	int m_pendingBackendOperations = 0;
};
