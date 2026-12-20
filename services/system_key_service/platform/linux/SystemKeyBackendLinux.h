#pragma once

#include "ISystemKeyBackend.h"

#include <QJsonObject>
#include <QSocketNotifier>
#include <QStringList>

#include <X11/Xlib.h>

#include <memory>

class SystemKeyBackendLinux final : public ISystemKeyBackend {
public:
	SystemKeyBackendLinux();
	~SystemKeyBackendLinux() override;

	void setToggleRequestedCallback(std::function<void()> callback) override;
	SystemKeySnapshot readSnapshot(QString* error = nullptr) override;
	bool setKeyRepeatEnabled(bool enabled, QString* error = nullptr) override;
	bool setKeyRepeatDelay(int delayMs, QString* error = nullptr) override;
	bool setKeyRepeatRate(int rate, QString* error = nullptr) override;
	bool setLayout(const QString& layoutId, QString* error = nullptr) override;
	bool addShortcut(const ShortcutItem& item, QString* error = nullptr) override;
	bool removeShortcut(const QString& rawKey, QString* error = nullptr) override;

private:
	bool runCommand(const QString& program, const QStringList& arguments,
		QString* standardOutput, QString* error) const;
	QJsonObject loadDescriptions(QString* error = nullptr) const;
	bool saveDescriptions(const QJsonObject& descriptions, QString* error = nullptr) const;
	QList<ShortcutItem> loadShortcuts(QString* error = nullptr) const;
	QString humanizeKey(const QString& rawKey) const;
	void processXEvents();
	void registerToggleHotkey();
	void unregisterToggleHotkey();

	QString m_descriptionFile;
	Display* m_display = nullptr;
	std::unique_ptr<QSocketNotifier> m_socketNotifier;
	unsigned int m_keyCodeK = 0;
	bool m_toggleAvailable = false;
	QString m_toggleUnavailableReason;
	std::function<void()> m_toggleCallback;
};
