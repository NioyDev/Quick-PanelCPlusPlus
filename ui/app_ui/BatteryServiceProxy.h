#pragma once

#include "Interfaz/ISystemBattery.h"
#include "IpcClient.h"

#include <QHash>
#include <QJsonObject>

class BatteryServiceProxy final : public ISystemBattery {
	Q_OBJECT

public:
	explicit BatteryServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;
	void setServiceState(ServiceState state, const QString& reason = {});

	BatteryInfo readBattery() override;
	QList<PowerProfile> availableProfiles() override;
	std::optional<PowerProfile> currentProfile() override;
	bool setProfile(PowerProfile profile) override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void operationError(const QString& code, const QString& message);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	void sendHello();
	bool sendRequest(const QString& method, const QJsonObject& params = {});
	void applySnapshot(const QJsonObject& json);

	IpcClient m_client;
	BatteryInfo m_battery;
	QList<PowerProfile> m_profiles;
	std::optional<PowerProfile> m_currentProfile;
	QHash<QString, QString> m_pendingRequests;
	QString m_pipeName;
	bool m_ready = false;
	bool m_available = false;
};
