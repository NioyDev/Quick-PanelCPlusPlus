#pragma once

#include "IpcClient.h"
#include "Interfaz/ISystemKey.h"

#include <QHash>
#include <QJsonObject>

class SystemKeyServiceProxy final : public ISystemKey {
	Q_OBJECT

public:
	explicit SystemKeyServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;
	void requestSnapshot() override;
	void setKeyRepeatEnabled(bool enabled) override;
	void setKeyRepeatDelay(int delayMs) override;
	void setKeyRepeatRate(int rate) override;
	void setLayout(const QString& layoutId) override;
	void addShortcut(const ShortcutItem& item) override;
	void removeShortcut(const QString& rawKey) override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void availabilityChanged(bool available, const QString& reason);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	struct PendingRequest {
		QString method;
		QString subject;
	};
	void sendHello();
	bool sendRequest(const QString& method, const QJsonObject& params = {},
		const QString& subject = {});
	void applySnapshot(const QJsonObject& json);

	IpcClient m_client;
	QHash<QString, PendingRequest> m_pendingRequests;
	bool m_ready = false;
	bool m_snapshotRequested = false;
	bool m_hasSnapshot = false;
	bool m_toggleAvailable = false;
};
