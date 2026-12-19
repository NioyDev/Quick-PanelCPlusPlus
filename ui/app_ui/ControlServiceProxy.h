#pragma once

#include "ControlTypes.h"
#include "IpcClient.h"
#include "Interfaz/ISystemControl.h"

#include <QHash>
#include <QMutex>

class ControlServiceProxy final : public ISystemControl {
	Q_OBJECT

public:
	explicit ControlServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;

	int getVolume() override;
	void setVolume(int volumePercent) override;
	MediaInfo getMediaInfo() override;
	void runPlayerctl(const QString& command) override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void operationError(const QString& code, const QString& message);
	void availabilityChanged(bool available, const QString& reason);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	void sendHello();
	bool sendRequest(const QString& method, const QJsonObject& params = {});
	void applySnapshot(const QJsonObject& json);

	IpcClient m_client;
	QHash<QString, QString> m_pendingRequests;
	mutable QMutex m_snapshotMutex;
	ControlSnapshot m_snapshot;
	bool m_ready = false;
	bool m_hasSnapshot = false;
};
