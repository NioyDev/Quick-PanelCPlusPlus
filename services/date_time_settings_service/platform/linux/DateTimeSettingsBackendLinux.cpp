#include "DateTimeSettingsBackendFactory.h"
#include "DateTimeSettingsBackendLinux.h"

#include <QProcess>
#include <QSet>
#include <QList>
#include <QStandardPaths>
#include <QStringList>

#include <memory>

namespace {
struct Command {
	QString program;
	QStringList arguments;
};

QList<Command> buildCandidates(const QString& desktop)
{
	const Command gnome{QStringLiteral("gnome-control-center"), {QStringLiteral("datetime")}};
	const Command plasma6{QStringLiteral("kcmshell6"), {QStringLiteral("kcm_clock")}};
	const Command plasma5{QStringLiteral("kcmshell5"), {QStringLiteral("clock")}};
	const Command cinnamon{QStringLiteral("cinnamon-settings"), {QStringLiteral("calendar")}};
	const Command mate{QStringLiteral("time-admin"), {}};
	const Command budgie{QStringLiteral("budgie-control-center"), {QStringLiteral("datetime")}};
	const Command lxqt{QStringLiteral("lxqt-admin-time"), {}};
	const Command xfce{QStringLiteral("xfce4-settings-manager"), {}};

	QList<Command> candidates;
	if (desktop.contains(QLatin1String("gnome")) || desktop.contains(QLatin1String("unity"))
		|| desktop.contains(QLatin1String("ubuntu")))
		candidates << gnome;
	if (desktop.contains(QLatin1String("kde")) || desktop.contains(QLatin1String("plasma")))
		candidates << plasma6 << plasma5;
	if (desktop.contains(QLatin1String("cinnamon")))
		candidates << cinnamon;
	if (desktop.contains(QLatin1String("mate")))
		candidates << mate;
	if (desktop.contains(QLatin1String("budgie")))
		candidates << budgie;
	if (desktop.contains(QLatin1String("lxqt")))
		candidates << lxqt;
	if (desktop.contains(QLatin1String("xfce")))
		candidates << xfce;
	candidates << gnome << plasma6 << plasma5 << cinnamon << mate << budgie << lxqt << xfce;
	return candidates;
}
}

bool DateTimeSettingsBackendLinux::openDateTimeSettings(QString* error)
{
	const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
	QSet<QString> attempted;
	for (const Command& candidate : buildCandidates(desktop)) {
		if (attempted.contains(candidate.program))
			continue;
		attempted.insert(candidate.program);
		const QString program = QStandardPaths::findExecutable(candidate.program);
		if (program.isEmpty())
			continue;
		if (QProcess::startDetached(program, candidate.arguments))
			return true;
	}

	if (error)
		*error = QStringLiteral("No supported date/time settings application was found for this desktop environment");
	return false;
}

std::unique_ptr<IDateTimeSettingsBackend> createDateTimeSettingsBackend()
{
	return std::make_unique<DateTimeSettingsBackendLinux>();
}
