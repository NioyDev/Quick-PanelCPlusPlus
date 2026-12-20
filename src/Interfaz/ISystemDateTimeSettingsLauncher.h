#pragma once

#include <QObject>
#include <QString>

class ISystemDateTimeSettingsLauncher : public QObject {
    Q_OBJECT

public:
    explicit ISystemDateTimeSettingsLauncher(QObject* parent = nullptr) : QObject(parent) {}
    ~ISystemDateTimeSettingsLauncher() override = default;

    // Returns whether the request was accepted by the local service; completion is asynchronous.
    virtual bool openDateTimeSettings() = 0;

signals:
    void operationFinished(bool success, const QString& error);
};