#include "IpcProtocol.h"

#include <QtEndian>
#include <QJsonDocument>
#include <QJsonParseError>

QByteArray IpcProtocol::encodeFrame(const QJsonObject& message, QString* error)
{
	const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
	if (payload.isEmpty() || static_cast<quint64>(payload.size()) > MaximumPayloadBytes) {
		if (error)
			*error = QStringLiteral("JSON payload is empty or exceeds the size limit");
		return {};
	}

	QByteArray frame(static_cast<qsizetype>(sizeof(quint32)), Qt::Uninitialized);
	qToBigEndian<quint32>(static_cast<quint32>(payload.size()),
		reinterpret_cast<uchar*>(frame.data()));
	frame.append(payload);
	return frame;
}

IpcProtocol::FrameStatus IpcProtocol::takeFrame(QByteArray& buffer,
	QJsonObject& message, QString* error)
{
	if (buffer.size() < static_cast<qsizetype>(sizeof(quint32)))
		return FrameStatus::Incomplete;

	const quint32 payloadSize = qFromBigEndian<quint32>(
		reinterpret_cast<const uchar*>(buffer.constData()));
	if (payloadSize == 0 || payloadSize > MaximumPayloadBytes) {
		if (error)
			*error = QStringLiteral("Invalid IPC frame size");
		return FrameStatus::Invalid;
	}

	const qsizetype frameSize = static_cast<qsizetype>(sizeof(quint32)) + payloadSize;
	if (buffer.size() < frameSize)
		return FrameStatus::Incomplete;

	QJsonParseError parseError{};
	const QJsonDocument document = QJsonDocument::fromJson(
		buffer.mid(static_cast<qsizetype>(sizeof(quint32)), payloadSize), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
		if (error)
			*error = parseError.errorString();
		return FrameStatus::Invalid;
	}

	message = document.object();
	buffer.remove(0, frameSize);
	return FrameStatus::Complete;
}

QJsonObject IpcProtocol::makeError(const QString& code, const QString& message)
{
	return {{QStringLiteral("code"), code}, {QStringLiteral("message"), message}};
}
