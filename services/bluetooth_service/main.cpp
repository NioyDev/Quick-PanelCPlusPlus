#include "BluetoothBackendFactory.h"
#include "BluetoothService.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(bluetoothServiceRuntimeLog, "quickpanel.bluetooth.runtime")

int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("QuickPanelBluetoothService"));

	const QStringList arguments = app.arguments();
	const qsizetype pipeIndex = arguments.indexOf(QStringLiteral("--pipe"));
	if (pipeIndex < 0 || pipeIndex + 1 >= arguments.size() || arguments.at(pipeIndex + 1).isEmpty()) {
		qCCritical(bluetoothServiceRuntimeLog) << "Missing required --pipe <name> argument";
		return 2;
	}

	BluetoothService service(createBluetoothBackend());
	QString error;
	if (!service.start(arguments.at(pipeIndex + 1), &error)) {
		qCCritical(bluetoothServiceRuntimeLog) << "Unable to start local server:" << error;
		return 1;
	}

	return app.exec();
}
