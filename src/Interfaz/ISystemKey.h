#pragma once

#include "SystemKeyTypes.h"

#include <QObject>
#include <QString>

class ISystemKey : public QObject {
    Q_OBJECT

public:
    explicit ISystemKey(QObject* parent = nullptr) : QObject(parent) {}
    ~ISystemKey() override = default;

    virtual void requestSnapshot() = 0;
    virtual void setKeyRepeatEnabled(bool enabled) = 0;
    virtual void setKeyRepeatDelay(int delayMs) = 0;
    virtual void setKeyRepeatRate(int rate) = 0;
    virtual void setLayout(const QString& layoutId) = 0;
    virtual void addShortcut(const ShortcutItem& item) = 0;
    virtual void removeShortcut(const QString& rawKey) = 0;

signals:
    void snapshotChanged(const SystemKeySnapshot& snapshot);
    void toggleRequested();
    void operationSucceeded(const QString& method, const QString& subject);
    void operationFailed(const QString& method, const QString& code, const QString& message);
};
