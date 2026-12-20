#include "SystemKeyBackendFactory.h"
#include "SystemKeyService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(systemKeyRuntimeLog, "quickpanel.systemkey.runtime")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QtSimpleApp"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(systemKeyRuntimeLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	SystemKeyService service(createSystemKeyBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(systemKeyRuntimeLog) << "Unable to start local server:" << error;
		return 1;
	}

	return app.exec();
}
