#include "ControlBackendFactory.h"
#include "ControlService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(controlServiceRuntimeLog, "quickpanel.control.runtime")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QuickPanelControlService"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(controlServiceRuntimeLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	ControlService service(createControlBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(controlServiceRuntimeLog) << "Unable to start local server:" << error;
		return 1;
	}

	return app.exec();
}
