#pragma once

#include "ApplicationCatalog.h"

#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <memory>
#include <QMap>

class QuickLauncherWindow final : public QMainWindow {
	Q_OBJECT

public:
	explicit QuickLauncherWindow(QWidget* parent = nullptr);

public slots:
	void toggleVisibility();

protected:
	void keyPressEvent(QKeyEvent* event) override;
	void focusOutEvent(QFocusEvent* event) override;
	void closeEvent(QCloseEvent* event) override;
	void showEvent(QShowEvent* event) override;

private:
	struct ApplicationCard {
		QPushButton* button = nullptr;
		QLabel* icon = nullptr;
		QLabel* name = nullptr;
		QString launchTarget;
	};

	void setupUi();
	void setupCss();
	void loadApplications();
	void requestSearch();
	void displayApplications();
	void centerOnScreen();

	QWidget* m_container = nullptr;
	QLineEdit* m_search = nullptr;
	QScrollArea* m_scroll = nullptr;
	QWidget* m_gridContainer = nullptr;
	QGridLayout* m_grid = nullptr;
	QMap<QString, QPushButton*> m_categoryButtons;
	QVector<ApplicationEntry> m_applications;
	QVector<ApplicationEntry> m_targetedApplications;
	QVector<ApplicationEntry> m_visibleApplications;
	QVector<ApplicationCard> m_applicationCards;
	QFutureWatcher<QVector<ApplicationEntry>>* m_catalogWatcher = nullptr;
	QFutureWatcher<QVector<ApplicationEntry>>* m_searchWatcher = nullptr;
	QFutureWatcher<QVector<ApplicationEntry>>* m_targetedSearchWatcher = nullptr;
	QTimer* m_filterTimer = nullptr;
	std::shared_ptr<std::atomic_bool> m_targetedSearchCancellation;
	QString m_searchQuery;
	QString m_searchCategory;
	QString m_filterWorkerQuery;
	QString m_filterWorkerCategory;
	QString m_targetedSearchQuery;
	QString m_activeCategory = QStringLiteral("Todas");
	bool m_catalogLoaded = false;
};
