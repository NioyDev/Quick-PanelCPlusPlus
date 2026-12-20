#pragma once

#include "IpcClient.h"
#include "Interfaz/ISystemDateTimeSettingsLauncher.h"

#include <QHash>
#include <QJsonObject>

class DateTimeSettingsServiceProxy final : public ISystemDateTimeSettingsLauncher {
	Q_OBJECT

public:
	explicit DateTimeSettingsServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;
	bool openDateTimeSettings() override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void serviceError(const QString& code, const QString& message);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	void sendHello();

	IpcClient m_client;
	QHash<QString, QString> m_pendingRequests;
	bool m_ready = false;
};
