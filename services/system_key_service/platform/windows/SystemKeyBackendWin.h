#pragma once

#include "ISystemKeyBackend.h"

#include <QAbstractNativeEventFilter>
#include <QMap>
#include <QJsonObject>

class SystemKeyBackendWin final : public ISystemKeyBackend, public QAbstractNativeEventFilter {
public:
	SystemKeyBackendWin();
	~SystemKeyBackendWin() override;

	void setToggleRequestedCallback(std::function<void()> callback) override;
	SystemKeySnapshot readSnapshot(QString* error = nullptr) override;
	bool setKeyRepeatEnabled(bool enabled, QString* error = nullptr) override;
	bool setKeyRepeatDelay(int delayMs, QString* error = nullptr) override;
	bool setKeyRepeatRate(int rate, QString* error = nullptr) override;
	bool setLayout(const QString& layoutId, QString* error = nullptr) override;
	bool addShortcut(const ShortcutItem& item, QString* error = nullptr) override;
	bool removeShortcut(const QString& rawKey, QString* error = nullptr) override;
	bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

private:
	void registerAllShortcuts();
	void unregisterAllShortcuts();
	bool parseRawKey(const QString& rawKey, unsigned int& modifiers, unsigned int& virtualKey) const;
	void executeCommand(const QString& command);
	QList<ShortcutItem> loadShortcuts(QString* error = nullptr) const;
	QJsonObject loadStore(QString* error = nullptr) const;
	bool saveStore(const QJsonObject& json, QString* error = nullptr) const;

	QString m_storageFile;
	QMap<int, QString> m_idToCommand;
	QMap<QString, int> m_rawKeyToId;
	std::function<void()> m_toggleCallback;
	int m_nextId = 0x6000;
	bool m_toggleRegistered = false;
	static constexpr int ToggleHotkeyId = 0x574B;
};
