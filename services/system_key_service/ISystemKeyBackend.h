#pragma once

#include "SystemKeyTypes.h"

#include <QString>

#include <functional>

class ISystemKeyBackend {
public:
	virtual ~ISystemKeyBackend() = default;
	virtual void setToggleRequestedCallback(std::function<void()> callback) = 0;
	virtual SystemKeySnapshot readSnapshot(QString* error = nullptr) = 0;
	virtual bool setKeyRepeatEnabled(bool enabled, QString* error = nullptr) = 0;
	virtual bool setKeyRepeatDelay(int delayMs, QString* error = nullptr) = 0;
	virtual bool setKeyRepeatRate(int rate, QString* error = nullptr) = 0;
	virtual bool setLayout(const QString& layoutId, QString* error = nullptr) = 0;
	virtual bool addShortcut(const ShortcutItem& item, QString* error = nullptr) = 0;
	virtual bool removeShortcut(const QString& rawKey, QString* error = nullptr) = 0;
};
