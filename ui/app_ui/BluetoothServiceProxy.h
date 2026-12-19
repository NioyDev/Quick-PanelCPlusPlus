#pragma once

#include "BluetoothTypes.h"
#include "Interfaz/ISystemBluetoothControl.h"
#include "IpcClient.h"
#include "ServiceTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QMutex>

#include <functional>

#include <atomic>

class BluetoothServiceProxy final : public QObject, public ISystemBluetoothControl {
	Q_OBJECT

public:
	explicit BluetoothServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;
	void setServiceState(ServiceState state, const QString& reason = {});

	bool isPowered() override;
	bool setPowered(bool enabled) override;
	bool setPoweredAsync(bool enabled, PowerChangeCallback callback) override;
	QList<BluetoothDeviceInfo> knownDevices() override;
	bool connectDevice(const QString& mac) override;
	bool disconnectDevice(const QString& mac) override;
	bool openBluetoothSettings() override;
	bool restartAdapter() override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void operationError(const QString& code, const QString& message);
	void serviceStateChanged(ServiceState state, const QString& reason);
	void availabilityChanged(bool available, const QString& reason);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	void sendHello();
	bool sendRequest(const QString& method, const QJsonObject& params = {});
	void sendPowerRequest(bool enabled, PowerChangeCallback callback);
	bool queueRequest(const QString& method, const QJsonObject& params = {});
	void applySnapshot(const QJsonObject& json);

	IpcClient m_client;
	QHash<QString, QString> m_pendingRequests;
	QHash<QString, PowerChangeCallback> m_pendingPowerChanges;
	mutable QMutex m_snapshotMutex;
	BluetoothSnapshot m_snapshot;
	QString m_pipeName;
	std::atomic_bool m_ready = false;
	bool m_hasSnapshot = false;
};
