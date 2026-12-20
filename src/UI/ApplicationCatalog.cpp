#include "ApplicationCatalog.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <memory>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <knownfolders.h>
#include <propsys.h>
#include <propkey.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#endif

namespace {
QStringList desktopDirectories()
{
	QStringList directories;
	for (const QString& directory : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
		directories.append(QDir(directory).filePath(QStringLiteral("applications")));
	directories.append(QStringLiteral("/usr/share/applications"));
	directories.append(QStringLiteral("/usr/local/share/applications"));
	directories.removeDuplicates();
	return directories;
}

QString desktopValue(const QString& filePath, const QString& key)
{
	QSettings settings(filePath, QSettings::IniFormat);
	settings.beginGroup(QStringLiteral("Desktop Entry"));
	const QString value = settings.value(key).toString().trimmed();
	settings.endGroup();
	return value;
}

QString expandDesktopExec(const QString& executable)
{
	QString expanded = executable;
	static const QStringList fieldCodes{
		QStringLiteral("%f"), QStringLiteral("%F"), QStringLiteral("%u"),
		QStringLiteral("%U"), QStringLiteral("%i"), QStringLiteral("%c"),
		QStringLiteral("%k")
	};
	for (const QString& code : fieldCodes)
		expanded.remove(code);
	return expanded.trimmed();
}

QString cleanExecutableTarget(const QString& displayIcon)
{
	QString target = displayIcon.trimmed();
	if (target.startsWith(QLatin1Char('"'))) {
		const qsizetype closingQuote = target.indexOf(QLatin1Char('"'), 1);
		if (closingQuote > 0)
			target = target.mid(1, closingQuote - 1);
	}
	const qsizetype comma = target.indexOf(QLatin1Char(','));
	if (comma >= 0)
		target = target.left(comma);
	return target.trimmed();
}

ApplicationEntry desktopEntry(const QString& filePath)
{
	ApplicationEntry entry;
	entry.name = desktopValue(filePath, QStringLiteral("Name"));
	entry.categories = desktopValue(filePath, QStringLiteral("Categories"));
	const QString icon = desktopValue(filePath, QStringLiteral("Icon"));
	if (QFileInfo::exists(icon))
		entry.icon = QIcon(icon);
	else
		entry.icon = QIcon::fromTheme(icon);
	if (entry.icon.isNull())
		entry.icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));

	const QString exec = expandDesktopExec(desktopValue(filePath, QStringLiteral("Exec")));
	const QStringList parts = QProcess::splitCommand(exec);
	if (!parts.isEmpty()) {
		entry.launchTarget = parts.constFirst();
		entry.launchArguments = parts.mid(1);
	}
	entry.workingDirectory = QFileInfo(filePath).absolutePath();
	return entry;
}

QString inferCategories(const QString& name)
{
	const QString lowerName = name.toLower();
	if (lowerName.contains(QStringLiteral("blender"))
		|| lowerName.contains(QStringLiteral("photo"))
		|| lowerName.contains(QStringLiteral("paint"))
		|| lowerName.contains(QStringLiteral("video")))
		return QStringLiteral("Graphics;AudioVideo;Video;");
	if (lowerName.contains(QStringLiteral("word"))
		|| lowerName.contains(QStringLiteral("excel"))
		|| lowerName.contains(QStringLiteral("powerpoint"))
		|| lowerName.contains(QStringLiteral("office")))
		return QStringLiteral("Office;");
	if (lowerName.contains(QStringLiteral("steam"))
		|| lowerName.contains(QStringLiteral("game")))
		return QStringLiteral("Game;");
	if (lowerName.contains(QStringLiteral("chrome"))
		|| lowerName.contains(QStringLiteral("edge"))
		|| lowerName.contains(QStringLiteral("firefox"))
		|| lowerName.contains(QStringLiteral("browser")))
		return QStringLiteral("Network;WebBrowser;");
	return QStringLiteral("Utility;System;");
}

QVector<ApplicationEntry> registryApplications()
{
	QVector<ApplicationEntry> entries;
	const QStringList registryRoots{
		QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
		QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
		QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
		QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall")
	};

	for (const QString& registryRoot : registryRoots) {
		QSettings settings(registryRoot, QSettings::NativeFormat);
		for (const QString& group : settings.childGroups()) {
			settings.beginGroup(group);
			const QString name = settings.value(QStringLiteral("DisplayName")).toString().trimmed();
			const QString displayIcon = settings.value(QStringLiteral("DisplayIcon")).toString();
			const QString installLocation = cleanExecutableTarget(
				settings.value(QStringLiteral("InstallLocation")).toString());
			settings.endGroup();
			if (name.isEmpty())
				continue;

			QString target = cleanExecutableTarget(displayIcon);
			if (!target.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
				|| !QFileInfo::exists(target)) {
				target.clear();
				if (!installLocation.isEmpty()) {
					const QDir installDirectory(installLocation);
					const QFileInfoList candidates = installDirectory.entryInfoList(
						QStringList{QStringLiteral("*.exe")}, QDir::Files, QDir::Name);
					for (const QFileInfo& candidate : candidates) {
						const QString candidateName = candidate.completeBaseName();
						if (candidateName.contains(name.section(QLatin1Char(' '), 0, 0), Qt::CaseInsensitive)
							|| candidateName.toLower().contains(QStringLiteral("main"))) {
							target = candidate.absoluteFilePath();
							break;
						}
					}
				}
			}
			if (target.isEmpty())
				continue;

			ApplicationEntry entry;
			entry.name = name;
			entry.categories = inferCategories(name);
			entry.launchTarget = target;
			entry.workingDirectory = QFileInfo(target).absolutePath();
			entry.icon = QFileIconProvider().icon(QFileInfo(target));
			entries.append(entry);
		}
	}

	const QStringList appPathRoots{
		QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths"),
		QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\App Paths"),
		QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths"),
		QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\App Paths")
	};
	for (const QString& registryRoot : appPathRoots) {
		QSettings settings(registryRoot, QSettings::NativeFormat);
		for (const QString& group : settings.childGroups()) {
			settings.beginGroup(group);
			const QString target = cleanExecutableTarget(settings.value(QString()).toString());
			settings.endGroup();
			if (target.isEmpty() || !QFileInfo::exists(target))
				continue;

			ApplicationEntry entry;
			entry.name = QFileInfo(group).completeBaseName();
			entry.categories = inferCategories(entry.name);
			entry.launchTarget = target;
			entry.workingDirectory = QFileInfo(target).absolutePath();
			entry.icon = QFileIconProvider().icon(QFileInfo(target));
			entries.append(entry);
		}
	}
	return entries;
}

#if defined(Q_OS_WIN)
using Microsoft::WRL::ComPtr;

HRESULT invokeDispatch(IDispatch* object, const wchar_t* name, WORD flags,
	VARIANT* arguments, UINT argumentCount, VARIANT* result = nullptr)
{
	if (!object)
		return E_POINTER;

	LPOLESTR mutableName = const_cast<LPOLESTR>(name);
	DISPID memberId = DISPID_UNKNOWN;
	HRESULT hr = object->GetIDsOfNames(IID_NULL, &mutableName, 1,
		LOCALE_USER_DEFAULT, &memberId);
	if (FAILED(hr))
		return hr;

	DISPPARAMS parameters{};
	parameters.rgvarg = arguments;
	parameters.cArgs = argumentCount;
	EXCEPINFO exception{};
	UINT argumentError = 0;
	return object->Invoke(memberId, IID_NULL, LOCALE_USER_DEFAULT, flags,
		&parameters, result, &exception, &argumentError);
}

QString dispatchStringProperty(IDispatch* object, const wchar_t* propertyName)
{
	VARIANT value;
	VariantInit(&value);
	if (FAILED(invokeDispatch(object, propertyName, DISPATCH_PROPERTYGET, nullptr, 0, &value)))
		return {};

	VARIANT text;
	VariantInit(&text);
	QString result;
	if (SUCCEEDED(VariantChangeType(&text, &value, 0, VT_BSTR)) && text.bstrVal)
		result = QString::fromWCharArray(text.bstrVal, SysStringLen(text.bstrVal));
	VariantClear(&text);
	VariantClear(&value);
	return result;
}

QString recordsetStringField(IDispatch* recordset, LONG index)
{
	VARIANT fieldsValue;
	VariantInit(&fieldsValue);
	if (FAILED(invokeDispatch(recordset, L"Fields", DISPATCH_PROPERTYGET, nullptr, 0, &fieldsValue))
		|| fieldsValue.vt != VT_DISPATCH || !fieldsValue.pdispVal) {
		VariantClear(&fieldsValue);
		return {};
	}

	VARIANT fieldIndex;
	VariantInit(&fieldIndex);
	fieldIndex.vt = VT_I4;
	fieldIndex.lVal = index;
	VARIANT fieldValue;
	VariantInit(&fieldValue);
	const HRESULT fieldHr = invokeDispatch(fieldsValue.pdispVal, L"Item",
		DISPATCH_PROPERTYGET, &fieldIndex, 1, &fieldValue);
	QString result;
	if (SUCCEEDED(fieldHr) && fieldValue.vt == VT_DISPATCH && fieldValue.pdispVal)
		result = dispatchStringProperty(fieldValue.pdispVal, L"Value");
	VariantClear(&fieldValue);
	VariantClear(&fieldsValue);
	return result;
}

struct WindowsSearchResults {
	QStringList packageFamilies;
	QVector<ApplicationEntry> executableEntries;
};

WindowsSearchResults queryWindowsSearch(const QString& query, const std::atomic_bool* cancellation)
{
	WindowsSearchResults results;
	const HRESULT initializeResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	const bool shouldUninitialize = SUCCEEDED(initializeResult);
	if (FAILED(initializeResult) && initializeResult != RPC_E_CHANGED_MODE)
		return results;

	CLSID connectionClass{};
	HRESULT hr = CLSIDFromProgID(L"ADODB.Connection", &connectionClass);
	ComPtr<IDispatch> connection;
	if (SUCCEEDED(hr))
		hr = CoCreateInstance(connectionClass, nullptr, CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&connection));

	if (SUCCEEDED(hr)) {
		VARIANT connectionString;
		VariantInit(&connectionString);
		connectionString.vt = VT_BSTR;
		connectionString.bstrVal = SysAllocString(
			L"Provider=Search.CollatorDSO;Extended Properties='Application=Windows';");
		if (!connectionString.bstrVal)
			hr = E_OUTOFMEMORY;
		else
			hr = invokeDispatch(connection.Get(), L"Open", DISPATCH_METHOD,
				&connectionString, 1);
		VariantClear(&connectionString);
	}

	ComPtr<IDispatch> recordset;
	if (SUCCEEDED(hr)) {
		QString escapedQuery = query;
		escapedQuery.replace(QLatin1Char('\''), QStringLiteral("''"));
		const QString sql = QStringLiteral(
			"SELECT TOP 100 System.ItemName, System.ItemPathDisplay, System.ItemType "
			"FROM SystemIndex WHERE System.FileName LIKE '%%1%' ")
			.arg(escapedQuery);
		VARIANT sqlArgument;
		VariantInit(&sqlArgument);
		sqlArgument.vt = VT_BSTR;
		sqlArgument.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(sql.utf16()));
		VARIANT recordsetValue;
		VariantInit(&recordsetValue);
		if (!sqlArgument.bstrVal)
			hr = E_OUTOFMEMORY;
		else
			hr = invokeDispatch(connection.Get(), L"Execute", DISPATCH_METHOD,
				&sqlArgument, 1, &recordsetValue);
		if (SUCCEEDED(hr) && recordsetValue.vt == VT_DISPATCH && recordsetValue.pdispVal)
			recordset = recordsetValue.pdispVal;
		else if (SUCCEEDED(hr))
			hr = E_UNEXPECTED;
		VariantClear(&recordsetValue);
		VariantClear(&sqlArgument);
	}

	if (SUCCEEDED(hr)) {
		for (int resultCount = 0; resultCount < 100; ++resultCount) {
			if (cancellation && cancellation->load(std::memory_order_relaxed))
				break;
			VARIANT eofValue;
			VariantInit(&eofValue);
			const HRESULT eofResult = invokeDispatch(recordset.Get(), L"EOF",
				DISPATCH_PROPERTYGET, nullptr, 0, &eofValue);
			const bool atEnd = FAILED(eofResult) || eofValue.vt != VT_BOOL || eofValue.boolVal == VARIANT_TRUE;
			VariantClear(&eofValue);
			if (atEnd)
				break;

			const QString path = recordsetStringField(recordset.Get(), 1);
			const QString type = recordsetStringField(recordset.Get(), 2);
			if (type.compare(QStringLiteral("Directory"), Qt::CaseInsensitive) == 0) {
				const QString family = QFileInfo(path).fileName();
				if (family.contains(QLatin1Char('.'))
					&& !results.packageFamilies.contains(family, Qt::CaseInsensitive))
					results.packageFamilies.append(family);
			} else if (QFileInfo(path).suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0
				&& QFileInfo::exists(path)) {
				ApplicationEntry entry;
				entry.name = QFileInfo(path).completeBaseName();
				entry.categories = inferCategories(entry.name);
				entry.launchTarget = path;
				entry.workingDirectory = QFileInfo(path).absolutePath();
				results.executableEntries.append(entry);
			}

			if (FAILED(invokeDispatch(recordset.Get(), L"MoveNext", DISPATCH_METHOD, nullptr, 0)))
				break;
		}
	}

	if (connection)
		invokeDispatch(connection.Get(), L"Close", DISPATCH_METHOD, nullptr, 0);
	recordset.Reset();
	connection.Reset();
	if (shouldUninitialize)
		CoUninitialize();
	return results;
}

QVector<ApplicationEntry> appsFolderEntries(const QStringList& packageFamilies)
{
	QVector<ApplicationEntry> entries;
	if (packageFamilies.isEmpty())
		return entries;

	const HRESULT initializeResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	const bool shouldUninitialize = SUCCEEDED(initializeResult);
	if (FAILED(initializeResult) && initializeResult != RPC_E_CHANGED_MODE)
		return entries;

	PIDLIST_ABSOLUTE appsFolderId = nullptr;
	if (FAILED(SHGetKnownFolderIDList(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, &appsFolderId))) {
		if (shouldUninitialize)
			CoUninitialize();
		return entries;
	}

	ComPtr<IShellFolder> desktopFolder;
	ComPtr<IShellFolder> appsFolder;
	HRESULT hr = SHGetDesktopFolder(&desktopFolder);
	if (SUCCEEDED(hr))
		hr = desktopFolder->BindToObject(appsFolderId, nullptr, IID_PPV_ARGS(&appsFolder));
	if (FAILED(hr)) {
		appsFolder.Reset();
		desktopFolder.Reset();
		CoTaskMemFree(appsFolderId);
		if (shouldUninitialize)
			CoUninitialize();
		return entries;
	}

	ComPtr<IEnumIDList> enumerator;
	hr = appsFolder->EnumObjects(nullptr, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &enumerator);
	if (SUCCEEDED(hr)) {
		PITEMID_CHILD childId = nullptr;
		while (enumerator->Next(1, &childId, nullptr) == S_OK) {
			PIDLIST_ABSOLUTE itemId = ILCombine(appsFolderId, childId);
			if (!itemId) {
				CoTaskMemFree(childId);
				continue;
			}

			ComPtr<IPropertyStore> propertyStore;
			hr = SHGetPropertyStoreFromIDList(itemId, GPS_DEFAULT, IID_PPV_ARGS(&propertyStore));
			if (FAILED(hr)) {
				CoTaskMemFree(childId);
				CoTaskMemFree(itemId);
				continue;
			}

			PROPVARIANT appUserModelId;
			PropVariantInit(&appUserModelId);
			if (SUCCEEDED(propertyStore->GetValue(PKEY_AppUserModel_ID, &appUserModelId))
				&& appUserModelId.vt == VT_LPWSTR && appUserModelId.pwszVal) {
				const QString appId = QString::fromWCharArray(appUserModelId.pwszVal);
				const QString family = appId.section(QLatin1Char('!'), 0, 0);
				const bool isIndexedPackage = std::any_of(packageFamilies.cbegin(), packageFamilies.cend(),
					[&family](const QString& packageFamily) {
						return family.compare(packageFamily, Qt::CaseInsensitive) == 0;
					});
				if (isIndexedPackage) {
					PWSTR displayName = nullptr;
					if (SUCCEEDED(SHGetNameFromIDList(itemId, SIGDN_NORMALDISPLAY, &displayName))) {
						ApplicationEntry entry;
						entry.name = QString::fromWCharArray(displayName);
						entry.categories = inferCategories(entry.name);
						entry.launchTarget = QStringLiteral("shell:AppsFolder\\%1").arg(appId);
						entries.append(entry);
						CoTaskMemFree(displayName);
					}
				}
			}
			PropVariantClear(&appUserModelId);
			CoTaskMemFree(childId);
			CoTaskMemFree(itemId);
		}
	}
	enumerator.Reset();
	appsFolder.Reset();
	desktopFolder.Reset();
	CoTaskMemFree(appsFolderId);
	if (shouldUninitialize)
		CoUninitialize();
	return entries;
}
#endif
}

QVector<ApplicationEntry> ApplicationCatalog::applications()
{
	static QVector<ApplicationEntry> cachedApplications;
	static bool catalogLoaded = false;
	if (catalogLoaded)
		return cachedApplications;

	QVector<ApplicationEntry> applications;

#if defined(Q_OS_LINUX)
	QStringList seen;
	for (const QString& directory : desktopDirectories()) {
		QDirIterator iterator(directory,
			QStringList{QStringLiteral("*.desktop")},
			QDir::Files, QDirIterator::Subdirectories);
		while (iterator.hasNext()) {
			const QString filePath = iterator.next();
			if (seen.contains(filePath))
				continue;
			seen.append(filePath);

			if (desktopValue(filePath, QStringLiteral("NoDisplay")).toLower() == QLatin1String("true")
				|| desktopValue(filePath, QStringLiteral("Hidden")).toLower() == QLatin1String("true"))
				continue;

			ApplicationEntry entry = desktopEntry(filePath);
			if (!entry.name.isEmpty() && !entry.launchTarget.isEmpty())
				applications.append(entry);
		}
	}
#elif defined(Q_OS_WIN)
	QStringList roots = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
	const QString appData = qEnvironmentVariable("APPDATA");
	const QString programData = qEnvironmentVariable("PROGRAMDATA");
	const QString userProfile = qEnvironmentVariable("USERPROFILE");
	const QString publicProfile = qEnvironmentVariable("PUBLIC");

	auto addPath = [&roots](const QString& path) {
		if (!path.isEmpty() && QDir(path).exists() && !roots.contains(path, Qt::CaseInsensitive))
			roots.append(path);
	};
	addPath(QDir(appData).filePath(QStringLiteral("Microsoft/Windows/Start Menu/Programs")));
	addPath(QDir(programData).filePath(QStringLiteral("Microsoft/Windows/Start Menu/Programs")));
	addPath(QDir(userProfile).filePath(QStringLiteral("Desktop")));
	addPath(QDir(publicProfile).filePath(QStringLiteral("Desktop")));
	addPath(QDir(appData).filePath(QStringLiteral("Microsoft/Windows/Start Menu")));
	addPath(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));

	QFileIconProvider iconProvider;
	QSet<QString> seen;
	for (const QString& root : roots) {
		QDirIterator iterator(root,
			QStringList{QStringLiteral("*.lnk"), QStringLiteral("*.url")},
			QDir::Files, QDirIterator::Subdirectories);
		while (iterator.hasNext()) {
			const QFileInfo file = QFileInfo(iterator.next());
			const QString launchTarget = file.absoluteFilePath();
			const QString normalizedTarget = launchTarget.toLower();
			if (seen.contains(normalizedTarget))
				continue;
			seen.insert(normalizedTarget);
			const QString lowerName = file.completeBaseName().toLower();
			if (lowerName.contains(QStringLiteral("uninstall"))
				|| lowerName.contains(QStringLiteral("desinstal")))
				continue;

			ApplicationEntry entry;
			entry.name = file.completeBaseName();
			entry.categories = inferCategories(entry.name);
			entry.launchTarget = launchTarget;
			entry.workingDirectory = file.absolutePath();
			entry.icon = iconProvider.icon(file);
			applications.append(entry);
		}
	}
#endif

#if defined(Q_OS_WIN)
	applications.append(registryApplications());
#endif

	std::sort(applications.begin(), applications.end(), [](const ApplicationEntry& left, const ApplicationEntry& right) {
		return left.name.toLower() < right.name.toLower();
	});
	applications.erase(std::unique(applications.begin(), applications.end(), [](const ApplicationEntry& left, const ApplicationEntry& right) {
		return left.name.compare(right.name, Qt::CaseInsensitive) == 0
			&& left.launchTarget.compare(right.launchTarget, Qt::CaseInsensitive) == 0;
	}), applications.end());
	cachedApplications = applications;
	catalogLoaded = true;
	return cachedApplications;
}

QVector<ApplicationEntry> ApplicationCatalog::applicationsMatchingQuery(
	const QString& query, const std::atomic_bool* cancellation)
{
#if defined(Q_OS_WIN)
	const QString normalizedQuery = query.trimmed();
	if (normalizedQuery.size() < 3 || normalizedQuery.size() > 128
		|| normalizedQuery.contains(QLatin1Char('/'))
		|| normalizedQuery.contains(QLatin1Char('\\')))
		return {};
	if (cancellation && cancellation->load(std::memory_order_relaxed))
		return {};

	const WindowsSearchResults indexedResults = queryWindowsSearch(normalizedQuery, cancellation);
	QVector<ApplicationEntry> matches;
	QSet<QString> seenTargets;
	for (const ApplicationEntry& entry : indexedResults.executableEntries) {
		if (!entry.name.contains(normalizedQuery, Qt::CaseInsensitive))
			continue;
		const QString normalizedTarget = entry.launchTarget.toLower();
		if (!seenTargets.contains(normalizedTarget)) {
			matches.append(entry);
			seenTargets.insert(normalizedTarget);
		}
	}

	if (!cancellation || !cancellation->load(std::memory_order_relaxed)) {
		const QVector<ApplicationEntry> packagedEntries = appsFolderEntries(indexedResults.packageFamilies);
		for (const ApplicationEntry& entry : packagedEntries) {
			if (!entry.name.contains(normalizedQuery, Qt::CaseInsensitive))
				continue;
			const QString normalizedTarget = entry.launchTarget.toLower();
			if (!seenTargets.contains(normalizedTarget)) {
				matches.append(entry);
				seenTargets.insert(normalizedTarget);
			}
		}
	}
	return matches;
#else
	Q_UNUSED(query);
	Q_UNUSED(cancellation);
	return {};
#endif
}

bool ApplicationCatalog::launch(const ApplicationEntry& entry, QString* error)
{
	if (entry.launchTarget.isEmpty()) {
		if (error)
			*error = QStringLiteral("The application has no launch target");
		return false;
	}

#if defined(Q_OS_LINUX)
	if (!entry.launchArguments.isEmpty()) {
		if (!QProcess::startDetached(entry.launchTarget, entry.launchArguments,
			entry.workingDirectory.isEmpty() ? QDir::currentPath() : entry.workingDirectory)) {
			if (error)
				*error = QStringLiteral("Unable to start application: %1").arg(entry.launchTarget);
			return false;
		}
		return true;
	}
	if (!QProcess::startDetached(entry.launchTarget, {},
		entry.workingDirectory.isEmpty() ? QDir::currentPath() : entry.workingDirectory)) {
		if (error)
			*error = QStringLiteral("Unable to start application: %1").arg(entry.launchTarget);
		return false;
	}
	return true;
#else
	if (entry.launchTarget.startsWith(QStringLiteral("shell:AppsFolder\\"), Qt::CaseInsensitive)) {
		if (!QProcess::startDetached(QStringLiteral("explorer.exe"), {entry.launchTarget})) {
			if (error)
				*error = QStringLiteral("Unable to activate application: %1").arg(entry.name);
			return false;
		}
		return true;
	}
	if (!QDesktopServices::openUrl(QUrl::fromLocalFile(entry.launchTarget))) {
		if (error)
			*error = QStringLiteral("Unable to open application: %1").arg(entry.launchTarget);
		return false;
	}
	return true;
#endif
}
