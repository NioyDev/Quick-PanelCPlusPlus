#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace IpcProtocol {

inline constexpr int Version = 2;
inline constexpr quint32 MaximumPayloadBytes = 4U * 1024U * 1024U;

enum class FrameStatus { Incomplete, Complete, Invalid };

QByteArray encodeFrame(const QJsonObject& message, QString* error = nullptr);
FrameStatus takeFrame(QByteArray& buffer, QJsonObject& message, QString* error = nullptr);
QJsonObject makeError(const QString& code, const QString& message);

}
