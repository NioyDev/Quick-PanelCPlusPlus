#pragma once

#include "IDisplayBrightnessBackend.h"
#include "IpcServer.h"

#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class QLocalSocket;

class DisplayBrightnessService final : public QObject {
	Q_OBJECT

public:
	explicit DisplayBrightnessService(std::unique_ptr<IDisplayBrightnessBackend> backend,
		QObject* parent = nullptr);
	bool start(const QString& pipeName, QString* error = nullptr);

private slots:
	void handleMessage(QLocalSocket* socket, const QJsonObject& message);
	void handleDisconnect(QLocalSocket* socket);
	void publishSnapshot();

private:
	void sendReady(QLocalSocket* socket);
	void sendResponse(QLocalSocket* socket, const QString& id,
		const QJsonObject& result, const QJsonObject& error = {});
	void broadcastSnapshot(const DisplayBrightnessSnapshot& snapshot);

	IpcServer m_server;
	std::unique_ptr<IDisplayBrightnessBackend> m_backend;
	QSet<QLocalSocket*> m_readyClients;
	QTimer m_snapshotTimer;
};
