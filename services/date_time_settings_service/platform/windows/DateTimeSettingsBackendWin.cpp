#include "DateTimeSettingsBackendFactory.h"
#include "DateTimeSettingsBackendWin.h"

#include <QProcess>

#include <memory>

bool DateTimeSettingsBackendWin::openDateTimeSettings(QString* error)
{
	if (QProcess::startDetached(QStringLiteral("control.exe"),
		{QStringLiteral("timedate.cpl")}))
		return true;

	if (QProcess::startDetached(QStringLiteral("explorer.exe"),
		{QStringLiteral("ms-settings:dateandtime")}))
		return true;

	if (error)
		*error = QStringLiteral("Windows could not launch Date & time Settings or the classic control panel");
	return false;
}

std::unique_ptr<IDateTimeSettingsBackend> createDateTimeSettingsBackend()
{
	return std::make_unique<DateTimeSettingsBackendWin>();
}
