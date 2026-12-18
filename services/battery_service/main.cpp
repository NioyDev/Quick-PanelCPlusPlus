#include "BatteryBackendFactory.h"
#include "BatteryService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(batteryServiceLog, "quickpanel.battery.service")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QuickPanelBatteryService"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(batteryServiceLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	BatteryService service(createBatteryBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(batteryServiceLog) << "Unable to start local server:" << error;
		return 1;
	}

	return app.exec();
}
