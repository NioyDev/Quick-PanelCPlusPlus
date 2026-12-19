#pragma once

#include "Interfaz/ISystemDisplayBrightness.h"
#include "IpcClient.h"
#include "ServiceTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>

#include <optional>

class DisplayBrightnessServiceProxy final : public ISystemDisplayBrightness {
	Q_OBJECT

public:
	explicit DisplayBrightnessServiceProxy(QObject* parent = nullptr);
	void connectToServer(const QString& pipeName);
	void disconnectFromServer();
	void sendShutdown();
	bool isConnected() const;
	void setServiceState(ServiceState state, const QString& reason = {});

	bool isAvailable() const override;
	std::optional<int> brightnessPercent() const override;
	bool setBrightnessPercent(int percent) override;

signals:
	void ready();
	void disconnected();
	void connectionError(const QString& reason);
	void operationError(const QString& code, const QString& message);
	void serviceStateChanged(ServiceState state, const QString& reason);

private slots:
	void handleMessage(const QJsonObject& message);

private:
	void sendHello();
	bool sendBrightnessSetRequest(int percent);
	void applySnapshot(const QJsonObject& json);

	IpcClient m_client;
	QHash<QString, QString> m_pendingRequests;
	QString m_pipeName;
	std::optional<int> m_brightness;
	std::optional<int> m_queuedBrightnessPercent;
	QString m_activeSetRequestId;
	int m_activeSetPercent = -1;
	bool m_ready = false;
	bool m_available = false;
	bool m_hasSnapshot = false;
};
