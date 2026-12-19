#include "ControlBackendLinux.h"

#include "ControlBackendFactory.h"

#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <algorithm>

namespace {
QString localArtworkPath(QString artwork)
{
	const QUrl url(artwork);
	if (url.isLocalFile())
		return url.toLocalFile();
	if (artwork.startsWith(QLatin1String("file://")))
		return QUrl::fromEncoded(artwork.toUtf8()).toLocalFile();
	return artwork;
}
}

bool ControlBackendLinux::runCommand(const QString& program, const QStringList& arguments,
	QString* standardOutput, QString* error, int timeoutMs) const
{
	QProcess process;
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
	process.setProcessEnvironment(environment);
	process.start(program, arguments);
	if (!process.waitForStarted(2000)) {
		if (error)
			*error = QStringLiteral("Unable to start %1: %2").arg(program, process.errorString());
		return false;
	}
	if (!process.waitForFinished(timeoutMs)) {
		process.kill();
		process.waitForFinished(500);
		if (error)
			*error = QStringLiteral("%1 did not finish within %2 ms").arg(program).arg(timeoutMs);
		return false;
	}

	const QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
	if (standardOutput)
		*standardOutput = output;
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		if (error) {
			const QString details = QString::fromUtf8(process.readAllStandardError()).trimmed();
			*error = details.isEmpty()
				? QStringLiteral("%1 exited with code %2").arg(program).arg(process.exitCode())
				: details;
		}
		return false;
	}
	return true;
}

ControlSnapshot ControlBackendLinux::readSnapshot()
{
	ControlSnapshot snapshot;
	QString output;
	QString error;
	if (runCommand(QStringLiteral("pactl"),
		{QStringLiteral("get-sink-volume"), QStringLiteral("@DEFAULT_SINK@")}, &output, &error)) {
		static const QRegularExpression volumePattern(QStringLiteral("/\\s*(\\d+)%"));
		const auto match = volumePattern.match(output);
		if (match.hasMatch()) {
			snapshot.volumeAvailable = true;
			snapshot.volumePercent = std::clamp(match.captured(1).toInt(), 0, 100);
		} else {
			snapshot.volumeReason = QStringLiteral("pactl returned an unrecognized default-sink volume");
		}
	} else {
		snapshot.volumeReason = error;
	}
	snapshot.media = readMediaInfo();
	return snapshot;
}

bool ControlBackendLinux::setVolume(int volumePercent, QString* error)
{
	const int clampedVolume = std::clamp(volumePercent, 0, 100);
	return runCommand(QStringLiteral("pactl"), {
		QStringLiteral("set-sink-volume"),
		QStringLiteral("@DEFAULT_SINK@"),
		QStringLiteral("%1%").arg(clampedVolume)
	}, nullptr, error);
}

bool ControlBackendLinux::runMediaCommand(const QString& command, QString* error)
{
	if (command != QLatin1String("previous") && command != QLatin1String("next")
		&& command != QLatin1String("play-pause")) {
		if (error)
			*error = QStringLiteral("Unsupported media command");
		return false;
	}
	const QString playerctlCommand = command == QLatin1String("play-pause")
		? QStringLiteral("play-pause") : command;
	return runCommand(QStringLiteral("playerctl"), {playerctlCommand}, nullptr, error);
}

MediaInfo ControlBackendLinux::readMediaInfo() const
{
	MediaInfo media;
	QString status;
	if (!runCommand(QStringLiteral("playerctl"), {QStringLiteral("status")}, &status, nullptr)
		|| (status != QLatin1String("Playing") && status != QLatin1String("Paused")))
		return media;

	media.isPlaying = status == QLatin1String("Playing");
	media.sessionActive = true;
	QString metadata;
	if (!runCommand(QStringLiteral("playerctl"), {
			QStringLiteral("metadata"), QStringLiteral("--format"),
			QStringLiteral("{{title}}\n{{artist}}\n{{mpris:artUrl}}")
		}, &metadata, nullptr))
		return media;

	const QStringList fields = metadata.split(QLatin1Char('\n'));
	if (!fields.isEmpty())
		media.title = fields.at(0).trimmed();
	if (fields.size() > 1)
		media.artist = fields.at(1).trimmed();
	if (fields.size() > 2)
		media.artPath = localArtworkPath(fields.at(2).trimmed());
	return media;
}

std::unique_ptr<IControlBackend> createControlBackend()
{
	return std::make_unique<ControlBackendLinux>();
}
