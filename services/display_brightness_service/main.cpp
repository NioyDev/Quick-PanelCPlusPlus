#include "DisplayBrightnessBackendFactory.h"
#include "DisplayBrightnessService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(displayBrightnessServiceRuntimeLog, "quickpanel.display_brightness.runtime")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QuickPanelDisplayBrightnessService"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(displayBrightnessServiceRuntimeLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	DisplayBrightnessService service(createDisplayBrightnessBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(displayBrightnessServiceRuntimeLog) << "Unable to start local server:" << error;
		return 1;
	}
	return app.exec();
}
