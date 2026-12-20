#include "DateTimeSettingsBackendFactory.h"
#include "DateTimeSettingsService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(dateTimeSettingsRuntimeLog, "quickpanel.datetime.runtime")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QuickPanelDateTimeSettingsService"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(dateTimeSettingsRuntimeLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	DateTimeSettingsService service(createDateTimeSettingsBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(dateTimeSettingsRuntimeLog) << "Unable to start local server:" << error;
		return 1;
	}

	return app.exec();
}
