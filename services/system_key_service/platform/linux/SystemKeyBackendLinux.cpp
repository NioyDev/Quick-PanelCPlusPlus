#include "SystemKeyBackendLinux.h"

#include "SystemKeyBackendFactory.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <X11/keysym.h>

#include <algorithm>
#include <memory>

Q_LOGGING_CATEGORY(systemKeyBackendLinuxLog, "quickpanel.systemkey.linux")

namespace {
int g_xErrorCode = 0;

int captureXError(Display*, XErrorEvent* event)
{
	g_xErrorCode = event->error_code;
	return 0;
}

void setError(QString* error, const QString& message)
{
	if (error)
		*error = message;
}
}

SystemKeyBackendLinux::SystemKeyBackendLinux()
	: m_descriptionFile(QDir::homePath() + QStringLiteral("atajos_desc.json"))
{
	m_display = XOpenDisplay(nullptr);
	if (!m_display) {
		m_toggleUnavailableReason = QStringLiteral("Global keyboard shortcuts require an X11 display; Wayland sessions are not supported");
		qCWarning(systemKeyBackendLinuxLog) << m_toggleUnavailableReason;
		return;
	}

	registerToggleHotkey();
	if (m_toggleAvailable) {
		m_socketNotifier = std::make_unique<QSocketNotifier>(ConnectionNumber(m_display), QSocketNotifier::Read);
		QObject::connect(m_socketNotifier.get(), &QSocketNotifier::activated, m_socketNotifier.get(), [this] {
			processXEvents();
		});
	}
}

SystemKeyBackendLinux::~SystemKeyBackendLinux()
{
	m_socketNotifier.reset();
	unregisterToggleHotkey();
	if (m_display)
		XCloseDisplay(m_display);
}

void SystemKeyBackendLinux::setToggleRequestedCallback(std::function<void()> callback)
{
	m_toggleCallback = std::move(callback);
}

SystemKeySnapshot SystemKeyBackendLinux::readSnapshot(QString* error)
{
	SystemKeySnapshot snapshot;
	snapshot.reservedToggleShortcut = QStringLiteral("<Super>k");
	snapshot.repeatToggleSupported = true;
	snapshot.toggleAvailable = m_toggleAvailable;
	snapshot.toggleUnavailableReason = m_toggleUnavailableReason;

	QString output;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"), QStringLiteral("/Default/KeyRepeat")
	}, &output, error))
		return {};
	const QString repeatValue = output.trimmed();
	if (repeatValue != QLatin1String("true") && repeatValue != QLatin1String("false")) {
		setError(error, QStringLiteral("Xfce returned an invalid keyboard repeat setting"));
		return {};
	}
	snapshot.repeatEnabled = repeatValue == QLatin1String("true");

	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"), QStringLiteral("/Default/KeyRepeatDelay")
	}, &output, error))
		return {};
	bool ok = false;
	snapshot.repeatDelayMs = output.trimmed().toInt(&ok);
	if (!ok || snapshot.repeatDelayMs < 0 || snapshot.repeatDelayMs > 1000) {
		setError(error, QStringLiteral("Xfce returned an invalid keyboard repeat delay"));
		return {};
	}

	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"), QStringLiteral("/Default/KeyRepeatRate")
	}, &output, error))
		return {};
	snapshot.repeatRate = output.trimmed().toInt(&ok);
	if (!ok || snapshot.repeatRate < 1 || snapshot.repeatRate > 100) {
		setError(error, QStringLiteral("Xfce returned an invalid keyboard repeat rate"));
		return {};
	}

	if (!runCommand(QStringLiteral("setxkbmap"), {QStringLiteral("-query")}, &output, error))
		return {};
	for (const QString& line : output.split(QLatin1Char('\n'))) {
		if (line.trimmed().startsWith(QStringLiteral("layout:"))) {
			snapshot.currentLayout = line.section(QLatin1Char(':'), 1).trimmed();
			break;
		}
	}
	if (snapshot.currentLayout.isEmpty()) {
		setError(error, QStringLiteral("setxkbmap did not report the active keyboard layout"));
		return {};
	}

	snapshot.shortcuts = loadShortcuts(error);
	if (error && !error->isEmpty())
		return {};
	return snapshot;
}

bool SystemKeyBackendLinux::setKeyRepeatEnabled(bool enabled, QString* error)
{
	const QString value = enabled ? QStringLiteral("true") : QStringLiteral("false");
	QString output;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"),
		QStringLiteral("/Default/KeyRepeat"), QStringLiteral("-n"), QStringLiteral("-t"),
		QStringLiteral("bool"), QStringLiteral("-s"), value
	}, nullptr, error))
		return false;
	return runCommand(QStringLiteral("xset"), {
		QStringLiteral("r"), enabled ? QStringLiteral("on") : QStringLiteral("off")
	}, &output, error);
}

bool SystemKeyBackendLinux::setKeyRepeatDelay(int delayMs, QString* error)
{
	if (delayMs < 0 || delayMs > 1000) {
		setError(error, QStringLiteral("Keyboard repeat delay is outside the supported UI range"));
		return false;
	}
	QString output;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"),
		QStringLiteral("/Default/KeyRepeatDelay"), QStringLiteral("-n"), QStringLiteral("-t"),
		QStringLiteral("int"), QStringLiteral("-s"), QString::number(delayMs)
	}, nullptr, error))
		return false;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"), QStringLiteral("/Default/KeyRepeatRate")
	}, &output, error))
		return false;
	bool ok = false;
	const int rate = output.trimmed().toInt(&ok);
	if (!ok) {
		setError(error, QStringLiteral("Xfce returned an invalid keyboard repeat rate"));
		return false;
	}
	return runCommand(QStringLiteral("xset"), {
		QStringLiteral("r"), QStringLiteral("rate"), QString::number(delayMs), QString::number(rate)
	}, nullptr, error);
}

bool SystemKeyBackendLinux::setKeyRepeatRate(int rate, QString* error)
{
	if (rate < 1 || rate > 100) {
		setError(error, QStringLiteral("Keyboard repeat rate is outside the supported UI range"));
		return false;
	}
	QString output;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"),
		QStringLiteral("/Default/KeyRepeatRate"), QStringLiteral("-n"), QStringLiteral("-t"),
		QStringLiteral("int"), QStringLiteral("-s"), QString::number(rate)
	}, nullptr, error))
		return false;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboards"), QStringLiteral("-p"), QStringLiteral("/Default/KeyRepeatDelay")
	}, &output, error))
		return false;
	bool ok = false;
	const int delay = output.trimmed().toInt(&ok);
	if (!ok) {
		setError(error, QStringLiteral("Xfce returned an invalid keyboard repeat delay"));
		return false;
	}
	return runCommand(QStringLiteral("xset"), {
		QStringLiteral("r"), QStringLiteral("rate"), QString::number(delay), QString::number(rate)
	}, nullptr, error);
}

bool SystemKeyBackendLinux::setLayout(const QString& layoutId, QString* error)
{
	if (layoutId.trimmed().isEmpty() || layoutId.size() > 64) {
		setError(error, QStringLiteral("Keyboard layout identifier is invalid"));
		return false;
	}
	if (!runCommand(QStringLiteral("setxkbmap"), {layoutId}, nullptr, error))
		return false;
	return runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboard-layout"), QStringLiteral("-p"),
		QStringLiteral("/Default/XkbDisable"), QStringLiteral("-n"), QStringLiteral("-t"),
		QStringLiteral("bool"), QStringLiteral("-s"), QStringLiteral("false")
	}, nullptr, error) && runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("keyboard-layout"), QStringLiteral("-p"),
		QStringLiteral("/Default/XkbLayout"), QStringLiteral("-n"), QStringLiteral("-t"),
		QStringLiteral("string"), QStringLiteral("-s"), layoutId
	}, nullptr, error);
}

bool SystemKeyBackendLinux::addShortcut(const ShortcutItem& item, QString* error)
{
	if (item.rawKey.compare(QStringLiteral("<Super>k"), Qt::CaseInsensitive) == 0) {
		setError(error, QStringLiteral("Super+K is reserved for toggling Quick Panel"));
		return false;
	}
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("xfce4-keyboard-shortcuts"),
		QStringLiteral("-p"), QStringLiteral("/commands/custom/") + item.rawKey,
		QStringLiteral("-n"), QStringLiteral("-t"), QStringLiteral("string"), QStringLiteral("-s"), item.command
	}, nullptr, error))
		return false;
	QJsonObject descriptions = loadDescriptions(error);
	if (error && !error->isEmpty())
		return false;
	descriptions.insert(item.rawKey, item.description);
	return saveDescriptions(descriptions, error);
}

bool SystemKeyBackendLinux::removeShortcut(const QString& rawKey, QString* error)
{
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("xfce4-keyboard-shortcuts"),
		QStringLiteral("-p"), QStringLiteral("/commands/custom/") + rawKey,
		QStringLiteral("-r"), QStringLiteral("-R")
	}, nullptr, error))
		return false;
	QJsonObject descriptions = loadDescriptions(error);
	if (error && !error->isEmpty())
		return false;
	descriptions.remove(rawKey);
	return saveDescriptions(descriptions, error);
}

bool SystemKeyBackendLinux::runCommand(const QString& program, const QStringList& arguments,
	QString* standardOutput, QString* error) const
{
	const QString executable = QStandardPaths::findExecutable(program);
	if (executable.isEmpty()) {
		setError(error, QStringLiteral("Required Linux command is unavailable: %1").arg(program));
		return false;
	}
	QProcess process;
	process.start(executable, arguments);
	if (!process.waitForStarted(2000)) {
		setError(error, QStringLiteral("Could not start %1: %2").arg(program, process.errorString()));
		return false;
	}
	if (!process.waitForFinished(5000)) {
		process.kill();
		process.waitForFinished(1000);
		setError(error, QStringLiteral("Timed out waiting for %1").arg(program));
		return false;
	}
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		const QString detail = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
		setError(error, detail.isEmpty()
			? QStringLiteral("%1 failed with exit code %2").arg(program).arg(process.exitCode())
			: QStringLiteral("%1 failed: %2").arg(program, detail));
		return false;
	}
	if (standardOutput)
		*standardOutput = QString::fromLocal8Bit(process.readAllStandardOutput());
	return true;
}

QJsonObject SystemKeyBackendLinux::loadDescriptions(QString* error) const
{
	QFile file(m_descriptionFile);
	if (!file.exists())
		return {};
	if (!file.open(QIODevice::ReadOnly)) {
		setError(error, QStringLiteral("Could not read the shortcut descriptions file"));
		return {};
	}
	QJsonParseError parseError{};
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
		setError(error, QStringLiteral("The shortcut descriptions file contains invalid JSON"));
		return {};
	}
	return document.object();
}

bool SystemKeyBackendLinux::saveDescriptions(const QJsonObject& descriptions, QString* error) const
{
	QFile file(m_descriptionFile);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		setError(error, QStringLiteral("Could not write the shortcut descriptions file"));
		return false;
	}
	if (file.write(QJsonDocument(descriptions).toJson(QJsonDocument::Compact)) < 0) {
		setError(error, QStringLiteral("Could not persist shortcut descriptions"));
		return false;
	}
	return true;
}

QList<ShortcutItem> SystemKeyBackendLinux::loadShortcuts(QString* error) const
{
	QList<ShortcutItem> items;
	const QJsonObject descriptions = loadDescriptions(error);
	if (error && !error->isEmpty())
		return items;
	QString output;
	if (!runCommand(QStringLiteral("xfconf-query"), {
		QStringLiteral("-c"), QStringLiteral("xfce4-keyboard-shortcuts"),
		QStringLiteral("-l"), QStringLiteral("-v")
	}, &output, error))
		return items;
	const QRegularExpression whitespace(QStringLiteral("\\s+"));
	for (const QString& line : output.split(QLatin1Char('\n'))) {
		if (!line.contains(QStringLiteral("/commands/custom/")))
			continue;
		const QStringList parts = line.split(whitespace, Qt::SkipEmptyParts);
		if (parts.size() < 2)
			continue;
		const QString rawKey = parts.front().section(QStringLiteral("/commands/custom/"), 1);
		const QString command = parts.mid(1).join(QLatin1Char(' '));
		if (command.trimmed() == QLatin1String("startup-notify"))
			continue;
		items.append({
			humanizeKey(rawKey), rawKey, command,
			descriptions.value(rawKey).toString()
		});
	}
	return items;
}

QString SystemKeyBackendLinux::humanizeKey(const QString& rawKey) const
{
	QString display = rawKey;
	static const QMap<QString, QString> replacements{
		{QStringLiteral("<Primary>"), QStringLiteral("Ctrl + ")},
		{QStringLiteral("<Control>"), QStringLiteral("Ctrl + ")},
		{QStringLiteral("<Alt>"), QStringLiteral("Alt + ")},
		{QStringLiteral("<Shift>"), QStringLiteral("Shift + ")},
		{QStringLiteral("<Super>"), QStringLiteral("Super + ")}
	};
	for (auto it = replacements.cbegin(); it != replacements.cend(); ++it)
		display.replace(it.key(), it.value());
	return display;
}

void SystemKeyBackendLinux::processXEvents()
{
	if (!m_display)
		return;
	while (XPending(m_display) > 0) {
		XEvent event{};
		XNextEvent(m_display, &event);
		if (event.type == KeyPress
			&& event.xkey.keycode == m_keyCodeK
			&& (event.xkey.state & Mod4Mask)
			&& m_toggleCallback)
			m_toggleCallback();
	}
}

void SystemKeyBackendLinux::registerToggleHotkey()
{
	if (!m_display)
		return;
	const Window root = DefaultRootWindow(m_display);
	m_keyCodeK = XKeysymToKeycode(m_display, XK_k);
	if (m_keyCodeK == 0) {
		m_toggleUnavailableReason = QStringLiteral("X11 could not resolve the K key for the global shortcut");
		return;
	}

	const unsigned int masks[] = {
		Mod4Mask, Mod4Mask | LockMask, Mod4Mask | Mod2Mask,
		Mod4Mask | LockMask | Mod2Mask
	};
	const XErrorHandler previousHandler = XSetErrorHandler(captureXError);
	g_xErrorCode = 0;
	for (unsigned int mask : masks)
		XGrabKey(m_display, static_cast<int>(m_keyCodeK), mask, root, True, GrabModeAsync, GrabModeAsync);
	XSync(m_display, False);
	XSetErrorHandler(previousHandler);
	if (g_xErrorCode != 0) {
		for (unsigned int mask : masks)
			XUngrabKey(m_display, static_cast<int>(m_keyCodeK), mask, root);
		XFlush(m_display);
		m_toggleUnavailableReason = QStringLiteral("X11 could not reserve the global Super+K shortcut; it may already be in use");
		qCWarning(systemKeyBackendLinuxLog) << m_toggleUnavailableReason;
		return;
	}
	m_toggleAvailable = true;
	XFlush(m_display);
}

void SystemKeyBackendLinux::unregisterToggleHotkey()
{
	if (!m_display || m_keyCodeK == 0)
		return;
	const Window root = DefaultRootWindow(m_display);
	const unsigned int masks[] = {
		Mod4Mask, Mod4Mask | LockMask, Mod4Mask | Mod2Mask,
		Mod4Mask | LockMask | Mod2Mask
	};
	for (unsigned int mask : masks)
		XUngrabKey(m_display, static_cast<int>(m_keyCodeK), mask, root);
	XFlush(m_display);
}

std::unique_ptr<ISystemKeyBackend> createSystemKeyBackend()
{
	return std::make_unique<SystemKeyBackendLinux>();
}
