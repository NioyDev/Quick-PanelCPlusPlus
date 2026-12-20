#include "SystemKeyBackendWin.h"

#include "SystemKeyBackendFactory.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <memory>

#include <windows.h>

Q_LOGGING_CATEGORY(systemKeyBackendWinLog, "quickpanel.systemkey.windows")

namespace {
constexpr UINT ToggleVirtualKey = 0x4B;

void setError(QString* error, const QString& message)
{
	if (error)
		*error = message;
}
}

SystemKeyBackendWin::SystemKeyBackendWin()
{
	const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	if (!QDir().mkpath(appData))
		qCWarning(systemKeyBackendWinLog) << "Could not create shortcut storage directory:" << appData;
	m_storageFile = appData + QStringLiteral("atajos_desc.json");

	m_toggleRegistered = RegisterHotKey(nullptr, ToggleHotkeyId, MOD_CONTROL | MOD_NOREPEAT,
		ToggleVirtualKey) != FALSE;
	if (!m_toggleRegistered)
		qCWarning(systemKeyBackendWinLog) << "Could not register Ctrl+K as the global panel shortcut";
	if (QCoreApplication::instance())
		QCoreApplication::instance()->installNativeEventFilter(this);
	registerAllShortcuts();
}

SystemKeyBackendWin::~SystemKeyBackendWin()
{
	unregisterAllShortcuts();
	if (QCoreApplication::instance())
		QCoreApplication::instance()->removeNativeEventFilter(this);
	if (m_toggleRegistered)
		UnregisterHotKey(nullptr, ToggleHotkeyId);
}

void SystemKeyBackendWin::setToggleRequestedCallback(std::function<void()> callback)
{
	m_toggleCallback = std::move(callback);
}

SystemKeySnapshot SystemKeyBackendWin::readSnapshot(QString* error)
{
	SystemKeySnapshot snapshot;
	snapshot.repeatEnabled = true;
	snapshot.reservedToggleShortcut = QStringLiteral("<Primary>k");
	snapshot.repeatToggleSupported = false;
	snapshot.toggleAvailable = m_toggleRegistered;
	if (!m_toggleRegistered)
		snapshot.toggleUnavailableReason = QStringLiteral("Windows could not register the global Ctrl+K shortcut");

	DWORD delay = 0;
	if (!SystemParametersInfo(SPI_GETKEYBOARDDELAY, 0, &delay, 0)) {
		setError(error, QStringLiteral("Windows could not read the keyboard repeat delay"));
		return {};
	}
	snapshot.repeatDelayMs = static_cast<int>((delay + 1) * 250);

	DWORD speed = 0;
	if (!SystemParametersInfo(SPI_GETKEYBOARDSPEED, 0, &speed, 0)) {
		setError(error, QStringLiteral("Windows could not read the keyboard repeat rate"));
		return {};
	}
	snapshot.repeatRate = qMax(1, static_cast<int>(speed));
	snapshot.currentLayout = QStringLiteral("es");
	snapshot.shortcuts = loadShortcuts(error);
	if (error && !error->isEmpty())
		return {};
	return snapshot;
}

bool SystemKeyBackendWin::setKeyRepeatEnabled(bool, QString* error)
{
	setError(error, QStringLiteral("Unsupported: Windows does not expose a supported key-repeat enable switch here"));
	return false;
}

bool SystemKeyBackendWin::setKeyRepeatDelay(int delayMs, QString* error)
{
	if (delayMs < 0 || delayMs > 1000) {
		setError(error, QStringLiteral("Keyboard repeat delay is outside the supported UI range"));
		return false;
	}
	const DWORD value = static_cast<DWORD>(std::clamp(delayMs / 250 - 1, 0, 3));
	if (!SystemParametersInfo(SPI_SETKEYBOARDDELAY, value, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
		setError(error, QStringLiteral("Windows could not update the keyboard repeat delay"));
		return false;
	}
	return true;
}

bool SystemKeyBackendWin::setKeyRepeatRate(int rate, QString* error)
{
	if (rate < 1 || rate > 100) {
		setError(error, QStringLiteral("Keyboard repeat rate is outside the supported UI range"));
		return false;
	}
	const DWORD value = static_cast<DWORD>(std::clamp(rate, 0, 31));
	if (!SystemParametersInfo(SPI_SETKEYBOARDSPEED, value, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
		setError(error, QStringLiteral("Windows could not update the keyboard repeat rate"));
		return false;
	}
	return true;
}

bool SystemKeyBackendWin::setLayout(const QString&, QString* error)
{
	setError(error, QStringLiteral("Unsupported: keyboard layout selection is not implemented by the Windows backend"));
	return false;
}

bool SystemKeyBackendWin::addShortcut(const ShortcutItem& item, QString* error)
{
	if (item.rawKey.compare(QStringLiteral("<Primary>k"), Qt::CaseInsensitive) == 0) {
		setError(error, QStringLiteral("Ctrl+K is reserved for toggling Quick Panel"));
		return false;
	}

	unsigned int modifiers = 0;
	unsigned int virtualKey = 0;
	if (!parseRawKey(item.rawKey, modifiers, virtualKey)) {
		setError(error, QStringLiteral("The shortcut key is not supported on Windows"));
		return false;
	}

	QJsonObject store = loadStore(error);
	if (error && !error->isEmpty())
		return false;
	store.insert(item.rawKey, QJsonObject{
		{QStringLiteral("displayKey"), item.displayKey},
		{QStringLiteral("command"), item.command},
		{QStringLiteral("description"), item.description}
	});
	if (!saveStore(store, error))
		return false;

	if (m_rawKeyToId.contains(item.rawKey)) {
		const int previousId = m_rawKeyToId.take(item.rawKey);
		UnregisterHotKey(nullptr, previousId);
		m_idToCommand.remove(previousId);
	}
	const int id = m_nextId++;
	if (!RegisterHotKey(nullptr, id, modifiers, virtualKey)) {
		setError(error, QStringLiteral("Windows could not register the shortcut; it may already be in use"));
		return false;
	}
	m_rawKeyToId.insert(item.rawKey, id);
	m_idToCommand.insert(id, item.command);
	return true;
}

bool SystemKeyBackendWin::removeShortcut(const QString& rawKey, QString* error)
{
	QJsonObject store = loadStore(error);
	if (error && !error->isEmpty())
		return false;
	store.remove(rawKey);
	if (!saveStore(store, error))
		return false;
	if (m_rawKeyToId.contains(rawKey)) {
		const int id = m_rawKeyToId.take(rawKey);
		UnregisterHotKey(nullptr, id);
		m_idToCommand.remove(id);
	}
	return true;
}

bool SystemKeyBackendWin::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result)
{
	Q_UNUSED(result);
	if (eventType != "windows_generic_MSG")
		return false;
	const auto* nativeMessage = static_cast<MSG*>(message);
	if (nativeMessage->message != WM_HOTKEY)
		return false;

	const int hotkeyId = static_cast<int>(nativeMessage->wParam);
	if (hotkeyId == ToggleHotkeyId) {
		if (m_toggleCallback)
			m_toggleCallback();
		return true;
	}
	const auto command = m_idToCommand.constFind(hotkeyId);
	if (command != m_idToCommand.cend()) {
		executeCommand(command.value());
		return true;
	}
	return false;
}

void SystemKeyBackendWin::registerAllShortcuts()
{
	unregisterAllShortcuts();
	QString error;
	const QJsonObject store = loadStore(&error);
	if (!error.isEmpty()) {
		qCWarning(systemKeyBackendWinLog) << "Could not load persisted shortcuts:" << error;
		return;
	}
	for (auto it = store.constBegin(); it != store.constEnd(); ++it) {
		unsigned int modifiers = 0;
		unsigned int virtualKey = 0;
		if (!parseRawKey(it.key(), modifiers, virtualKey)) {
			qCWarning(systemKeyBackendWinLog) << "Ignoring unsupported persisted shortcut:" << it.key();
			continue;
		}
		const int id = m_nextId++;
		if (!RegisterHotKey(nullptr, id, modifiers, virtualKey)) {
			qCWarning(systemKeyBackendWinLog) << "Could not register persisted shortcut:" << it.key();
			continue;
		}
		m_rawKeyToId.insert(it.key(), id);
		m_idToCommand.insert(id, it.value().toObject().value(QStringLiteral("command")).toString());
	}
}

void SystemKeyBackendWin::unregisterAllShortcuts()
{
	for (int id : m_rawKeyToId)
		UnregisterHotKey(nullptr, id);
	m_rawKeyToId.clear();
	m_idToCommand.clear();
}

bool SystemKeyBackendWin::parseRawKey(const QString& rawKey, unsigned int& modifiers,
	unsigned int& virtualKey) const
{
	modifiers = MOD_NOREPEAT;
	QString key = rawKey;
	if (key.contains(QStringLiteral("<Primary>"))) {
		modifiers |= MOD_CONTROL;
		key.remove(QStringLiteral("<Primary>"));
	}
	if (key.contains(QStringLiteral("<Alt>"))) {
		modifiers |= MOD_ALT;
		key.remove(QStringLiteral("<Alt>"));
	}
	if (key.contains(QStringLiteral("<Shift>"))) {
		modifiers |= MOD_SHIFT;
		key.remove(QStringLiteral("<Shift>"));
	}
	if (key.contains(QStringLiteral("<Super>"))) {
		modifiers |= MOD_WIN;
		key.remove(QStringLiteral("<Super>"));
	}
	key = key.trimmed().toUpper();
	if (key.isEmpty())
		return false;
	if (key.size() == 1) {
		const char character = key.at(0).toLatin1();
		if ((character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9')) {
			virtualKey = static_cast<unsigned int>(character);
			return true;
		}
	}

	static const QMap<QString, unsigned int> specialKeys{
		{QStringLiteral("SPACE"), VK_SPACE}, {QStringLiteral("RETURN"), VK_RETURN},
		{QStringLiteral("ENTER"), VK_RETURN}, {QStringLiteral("TAB"), VK_TAB},
		{QStringLiteral("ESC"), VK_ESCAPE}, {QStringLiteral("ESCAPE"), VK_ESCAPE},
		{QStringLiteral("BACKSPACE"), VK_BACK}, {QStringLiteral("DELETE"), VK_DELETE},
		{QStringLiteral("INSERT"), VK_INSERT}, {QStringLiteral("HOME"), VK_HOME},
		{QStringLiteral("END"), VK_END}, {QStringLiteral("PAGEUP"), VK_PRIOR},
		{QStringLiteral("PAGEDOWN"), VK_NEXT}, {QStringLiteral("UP"), VK_UP},
		{QStringLiteral("DOWN"), VK_DOWN}, {QStringLiteral("LEFT"), VK_LEFT},
		{QStringLiteral("RIGHT"), VK_RIGHT}, {QStringLiteral("F1"), VK_F1},
		{QStringLiteral("F2"), VK_F2}, {QStringLiteral("F3"), VK_F3},
		{QStringLiteral("F4"), VK_F4}, {QStringLiteral("F5"), VK_F5},
		{QStringLiteral("F6"), VK_F6}, {QStringLiteral("F7"), VK_F7},
		{QStringLiteral("F8"), VK_F8}, {QStringLiteral("F9"), VK_F9},
		{QStringLiteral("F10"), VK_F10}, {QStringLiteral("F11"), VK_F11},
		{QStringLiteral("F12"), VK_F12}
	};
	const auto special = specialKeys.constFind(key);
	if (special != specialKeys.cend()) {
		virtualKey = special.value();
		return true;
	}
	const SHORT scan = VkKeyScanW(key.at(0).unicode());
	if (scan == -1)
		return false;
	virtualKey = LOBYTE(scan);
	return true;
}

void SystemKeyBackendWin::executeCommand(const QString& command)
{
	if (command.trimmed().isEmpty())
		return;
	if (!QProcess::startDetached(QStringLiteral("powershell.exe"), {
		QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
		QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"), QStringLiteral("-Command"), command
	}))
		qCWarning(systemKeyBackendWinLog) << "Could not launch shortcut command";
}

QList<ShortcutItem> SystemKeyBackendWin::loadShortcuts(QString* error) const
{
	QList<ShortcutItem> shortcuts;
	const QJsonObject store = loadStore(error);
	if (error && !error->isEmpty())
		return shortcuts;
	for (auto it = store.constBegin(); it != store.constEnd(); ++it) {
		const QJsonObject object = it.value().toObject();
		if (!object.value(QStringLiteral("displayKey")).isString()
			|| !object.value(QStringLiteral("command")).isString()
			|| !object.value(QStringLiteral("description")).isString()) {
			setError(error, QStringLiteral("The persisted shortcut store contains malformed entries"));
			return {};
		}
		shortcuts.append({
			object.value(QStringLiteral("displayKey")).toString(), it.key(),
			object.value(QStringLiteral("command")).toString(),
			object.value(QStringLiteral("description")).toString()
		});
	}
	return shortcuts;
}

QJsonObject SystemKeyBackendWin::loadStore(QString* error) const
{
	QFile file(m_storageFile);
	if (!file.exists())
		return {};
	if (!file.open(QIODevice::ReadOnly)) {
		setError(error, QStringLiteral("Could not read the shortcut store"));
		return {};
	}
	QJsonParseError parseError{};
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
		setError(error, QStringLiteral("The persisted shortcut store contains invalid JSON"));
		return {};
	}
	return document.object();
}

bool SystemKeyBackendWin::saveStore(const QJsonObject& json, QString* error) const
{
	QFile file(m_storageFile);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		setError(error, QStringLiteral("Could not write the shortcut store"));
		return false;
	}
	if (file.write(QJsonDocument(json).toJson(QJsonDocument::Compact)) < 0) {
		setError(error, QStringLiteral("Could not persist the shortcut store"));
		return false;
	}
	return true;
}

std::unique_ptr<ISystemKeyBackend> createSystemKeyBackend()
{
	return std::make_unique<SystemKeyBackendWin>();
}
