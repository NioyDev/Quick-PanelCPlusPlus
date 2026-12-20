#pragma once

#include <QIcon>
#include <QString>
#include <QVector>

#include <atomic>

struct ApplicationEntry {
	QString name;
	QString categories;
	QString launchTarget;
	QStringList launchArguments;
	QString workingDirectory;
	QIcon icon;
};

class ApplicationCatalog {
public:
	static QVector<ApplicationEntry> applications();
	static QVector<ApplicationEntry> applicationsMatchingQuery(
		const QString& query, const std::atomic_bool* cancellation = nullptr);
	static bool launch(const ApplicationEntry& entry, QString* error = nullptr);
};
