#include "QuickLauncherWindow.h"

#include <QApplication>
#include <QGuiApplication>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QHBoxLayout>
#include <QScreen>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <QtConcurrent/QtConcurrentRun>

namespace {
const QMap<QString, QStringList> CategoryKeywords{
	{QStringLiteral("Todas"), {}},
	{QStringLiteral("Internet"), {QStringLiteral("Network"), QStringLiteral("WebBrowser"), QStringLiteral("Email")}},
	{QStringLiteral("Juegos"), {QStringLiteral("Game")}},
	{QStringLiteral("Oficina"), {QStringLiteral("Office")}},
	{QStringLiteral("Multimedia"), {QStringLiteral("AudioVideo"), QStringLiteral("Audio"), QStringLiteral("Video"), QStringLiteral("Graphics")}},
	{QStringLiteral("Sistema"), {QStringLiteral("System"), QStringLiteral("Settings"), QStringLiteral("Utility")}}
};
}

QuickLauncherWindow::QuickLauncherWindow(QWidget* parent)
	: QMainWindow(parent)
{
	setWindowTitle(QStringLiteral("Quick Launcher"));
	setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_DeleteOnClose, false);
	resize(650, 500);
	setupUi();
	setupCss();
	loadApplications();
}

void QuickLauncherWindow::setupUi()
{
	m_container = new QWidget(this);
	m_container->setObjectName(QStringLiteral("launcher_box"));
	setCentralWidget(m_container);

	auto* mainLayout = new QVBoxLayout(m_container);
	mainLayout->setContentsMargins(20, 20, 20, 20);
	mainLayout->setSpacing(12);

	m_search = new QLineEdit(m_container);
	m_search->setObjectName(QStringLiteral("launcher_search"));
	m_search->setPlaceholderText(tr("Buscar aplicaciones..."));
	m_search->setClearButtonEnabled(true);
	m_filterTimer = new QTimer(this);
	m_filterTimer->setSingleShot(true);
	m_filterTimer->setInterval(50);
	connect(m_filterTimer, &QTimer::timeout, this, &QuickLauncherWindow::requestSearch);
	connect(m_search, &QLineEdit::textChanged, this, [this](const QString&) {
		if (m_targetedSearchCancellation)
			m_targetedSearchCancellation->store(true, std::memory_order_relaxed);
		m_filterTimer->start();
	});
	mainLayout->addWidget(m_search);

	auto* categoryRow = new QWidget(m_container);
	auto* categoryLayout = new QHBoxLayout(categoryRow);
	categoryLayout->setContentsMargins(0, 0, 0, 0);
	categoryLayout->setSpacing(8);
	categoryLayout->addStretch();
	for (auto it = CategoryKeywords.constBegin(); it != CategoryKeywords.constEnd(); ++it) {
		auto* button = new QPushButton(it.key(), categoryRow);
		button->setObjectName(QStringLiteral("cat_btn"));
		button->setCursor(Qt::PointingHandCursor);
		connect(button, &QPushButton::clicked, this, [this, button](bool) {
			for (auto* categoryButton : m_categoryButtons)
				categoryButton->setProperty("active", false);
			button->setProperty("active", true);
			button->style()->unpolish(button);
			button->style()->polish(button);
			for (auto* categoryButton : m_categoryButtons) {
				categoryButton->style()->unpolish(categoryButton);
				categoryButton->style()->polish(categoryButton);
			}
			m_activeCategory = button->text();
			if (m_targetedSearchCancellation)
				m_targetedSearchCancellation->store(true, std::memory_order_relaxed);
			m_filterTimer->start();
		});
		m_categoryButtons.insert(it.key(), button);
		categoryLayout->addWidget(button);
	}
	categoryLayout->addStretch();
	m_categoryButtons.value(QStringLiteral("Todas"))->setProperty("active", true);
	mainLayout->addWidget(categoryRow);

	m_gridContainer = new QWidget(m_container);
	m_grid = new QGridLayout(m_gridContainer);
	m_grid->setContentsMargins(0, 0, 0, 0);
	m_grid->setHorizontalSpacing(8);
	m_grid->setVerticalSpacing(8);
	m_scroll = new QScrollArea(m_container);
	m_scroll->setObjectName(QStringLiteral("launcher_scroll"));
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_scroll->setWidget(m_gridContainer);
	mainLayout->addWidget(m_scroll, 1);
}

void QuickLauncherWindow::setupCss()
{
	setStyleSheet(QStringLiteral(R"(
		QWidget#launcher_box {
			background: rgba(24, 24, 27, 245);
			border: 1px solid #27272a;
			border-radius: 24px;
		}
		QLineEdit#launcher_search {
			background: #27272a;
			color: #ffffff;
			border: 1px solid #3f3f46;
			border-radius: 12px;
			padding: 12px 16px;
			font-size: 15px;
		}
		QPushButton#cat_btn {
			background: transparent;
			color: #a1a1aa;
			border: 1px solid #3f3f46;
			border-radius: 16px;
			padding: 6px 16px;
			font-size: 13px;
			font-weight: bold;
		}
		QPushButton#cat_btn:hover { background: rgba(255, 255, 255, 20); color: #ffffff; }
		QPushButton#cat_btn[active="true"] {
			background: #3b82f6;
			color: #ffffff;
			border-color: #3b82f6;
		}
		QPushButton#app_btn {
			background: transparent;
			border: none;
			border-radius: 16px;
			padding: 12px 8px;
			text-align: center;
		}
		QPushButton#app_btn:hover { background: rgba(255, 255, 255, 20); }
		QLabel#app_label { color: #fafafa; font-size: 12px; }
		QScrollArea#launcher_scroll, QWidget#launcher_scroll, QScrollArea#launcher_scroll > QWidget > QWidget {
			background: transparent;
			border: none;
		}
	)"));
}

void QuickLauncherWindow::loadApplications()
{
	m_catalogWatcher = new QFutureWatcher<QVector<ApplicationEntry>>(this);
	connect(m_catalogWatcher, &QFutureWatcher<QVector<ApplicationEntry>>::finished, this, [this] {
		m_applications = m_catalogWatcher->result();
		m_catalogLoaded = true;
		m_filterTimer->start();
	});
	m_catalogWatcher->setFuture(QtConcurrent::run([] {
		return ApplicationCatalog::applications();
	}));

	m_searchWatcher = new QFutureWatcher<QVector<ApplicationEntry>>(this);
	connect(m_searchWatcher, &QFutureWatcher<QVector<ApplicationEntry>>::finished, this, [this] {
		if (m_filterWorkerQuery == m_search->text().trimmed()
			&& m_filterWorkerCategory == m_activeCategory) {
			m_searchQuery = m_filterWorkerQuery;
			m_searchCategory = m_filterWorkerCategory;
			m_visibleApplications = m_searchWatcher->result();
			if (m_targetedSearchQuery == m_searchQuery) {
				const QStringList keywords = CategoryKeywords.value(m_searchCategory);
				for (const ApplicationEntry& entry : m_targetedApplications) {
					if (m_visibleApplications.size() >= 120
						|| !entry.name.contains(m_searchQuery, Qt::CaseInsensitive))
						continue;
					if (m_searchCategory != QLatin1String("Todas")) {
						bool matchesCategory = false;
						for (const QString& keyword : keywords) {
							if (entry.categories.contains(keyword, Qt::CaseInsensitive)) {
								matchesCategory = true;
								break;
							}
						}
						if (!matchesCategory)
							continue;
					}
					const bool alreadyListed = std::any_of(m_visibleApplications.cbegin(),
						m_visibleApplications.cend(), [&entry](const ApplicationEntry& visible) {
							return visible.launchTarget.compare(entry.launchTarget, Qt::CaseInsensitive) == 0;
						});
					if (!alreadyListed)
						m_visibleApplications.append(entry);
				}
			}
			displayApplications();
		} else {
			m_filterTimer->start();
		}
	});

	m_targetedSearchWatcher = new QFutureWatcher<QVector<ApplicationEntry>>(this);
	connect(m_targetedSearchWatcher, &QFutureWatcher<QVector<ApplicationEntry>>::finished, this, [this] {
		if (m_targetedSearchCancellation
			&& !m_targetedSearchCancellation->load(std::memory_order_relaxed)
			&& m_targetedSearchQuery == m_search->text().trimmed()
			&& m_searchCategory == m_activeCategory) {
			m_targetedApplications = m_targetedSearchWatcher->result();
			if (m_searchQuery == m_targetedSearchQuery) {
				const QStringList keywords = CategoryKeywords.value(m_searchCategory);
				for (const ApplicationEntry& entry : m_targetedApplications) {
					if (m_visibleApplications.size() >= 120
						|| !entry.name.contains(m_searchQuery, Qt::CaseInsensitive))
						continue;
					if (m_searchCategory != QLatin1String("Todas")) {
						bool matchesCategory = false;
						for (const QString& keyword : keywords) {
							if (entry.categories.contains(keyword, Qt::CaseInsensitive)) {
								matchesCategory = true;
								break;
							}
						}
						if (!matchesCategory)
							continue;
					}
					const bool alreadyListed = std::any_of(m_visibleApplications.cbegin(),
						m_visibleApplications.cend(), [&entry](const ApplicationEntry& visible) {
							return visible.launchTarget.compare(entry.launchTarget, Qt::CaseInsensitive) == 0;
						});
					if (!alreadyListed)
						m_visibleApplications.append(entry);
				}
				displayApplications();
			}
		}
		if (m_searchQuery != m_search->text().trimmed()
			|| m_searchCategory != m_activeCategory
			|| (m_targetedSearchCancellation
				&& m_targetedSearchCancellation->load(std::memory_order_relaxed)
				&& m_search->text().trimmed().size() >= 3))
			m_filterTimer->start();
	});

	for (int index = 0; index < 120; ++index) {
		auto* button = new QPushButton(m_gridContainer);
		button->setObjectName(QStringLiteral("app_btn"));
		button->setCursor(Qt::PointingHandCursor);
		button->setFixedSize(96, 104);

		auto* layout = new QVBoxLayout(button);
		layout->setContentsMargins(8, 8, 8, 8);
		layout->setSpacing(6);

		auto* iconLabel = new QLabel(button);
		iconLabel->setObjectName(QStringLiteral("app_icon"));
		iconLabel->setAlignment(Qt::AlignCenter);
		layout->addWidget(iconLabel);

		auto* nameLabel = new QLabel(button);
		nameLabel->setObjectName(QStringLiteral("app_label"));
		nameLabel->setAlignment(Qt::AlignCenter);
		nameLabel->setWordWrap(true);
		layout->addWidget(nameLabel);
		button->hide();
		connect(button, &QPushButton::clicked, this, [this, button] {
			if (m_searchQuery != m_search->text().trimmed()
				|| m_searchCategory != m_activeCategory)
				return;
			const int index = button->property("visibleIndex").toInt();
			if (index < 0 || index >= m_visibleApplications.size())
				return;
			QString error;
			if (!ApplicationCatalog::launch(m_visibleApplications.at(index), &error)) {
				QMessageBox::warning(this, tr("No se pudo iniciar la aplicación"), error);
				return;
			}
			hide();
		});

		const int row = index / 6;
		const int column = index % 6;
		m_grid->addWidget(button, row, column);
		m_applicationCards.append({button, iconLabel, nameLabel, QString()});
	}
}

void QuickLauncherWindow::requestSearch()
{
	if (!m_catalogLoaded)
		return;

	m_searchQuery = m_search->text().trimmed();
	m_searchCategory = m_activeCategory;
	const QString text = m_searchQuery.toLower();
	const QString category = m_searchCategory;
	const QStringList keywords = CategoryKeywords.value(category);

	if (!m_searchWatcher->isRunning()) {
		m_filterWorkerQuery = m_searchQuery;
		m_filterWorkerCategory = m_searchCategory;
		const QVector<ApplicationEntry> applications = m_applications;
		m_searchWatcher->setFuture(QtConcurrent::run([applications, text, category, keywords] {
			QVector<ApplicationEntry> matches;
			const int limit = text.isEmpty() ? 60 : 120;
			for (const ApplicationEntry& entry : applications) {
				if (matches.size() >= limit)
					break;
				if (!text.isEmpty() && !entry.name.contains(text, Qt::CaseInsensitive))
					continue;
				if (category != QLatin1String("Todas")) {
					bool matchesCategory = false;
					for (const QString& keyword : keywords) {
						if (entry.categories.contains(keyword, Qt::CaseInsensitive)) {
							matchesCategory = true;
							break;
						}
					}
					if (!matchesCategory)
						continue;
				}
				matches.append(entry);
			}
			return matches;
		}));
	}

#if defined(Q_OS_WIN)
	if (text.size() >= 3 && !m_targetedSearchWatcher->isRunning()) {
		m_targetedSearchQuery = m_searchQuery;
		m_targetedApplications.clear();
		m_targetedSearchCancellation = std::make_shared<std::atomic_bool>(false);
		const auto cancellation = m_targetedSearchCancellation;
		m_targetedSearchWatcher->setFuture(QtConcurrent::run([text, cancellation] {
			return ApplicationCatalog::applicationsMatchingQuery(text, cancellation.get());
		}));
	} else if (text.size() < 3) {
		m_targetedApplications.clear();
		m_targetedSearchQuery.clear();
	}
#endif
}

void QuickLauncherWindow::displayApplications()
{
	const int iconSize = qMax(48, style()->pixelMetric(QStyle::PM_LargeIconSize));
	for (int index = 0; index < m_applicationCards.size(); ++index) {
		ApplicationCard& card = m_applicationCards[index];
		if (index >= m_visibleApplications.size()) {
			card.button->hide();
			continue;
		}

		const ApplicationEntry& entry = m_visibleApplications.at(index);
		card.button->setProperty("visibleIndex", index);
		if (card.launchTarget != entry.launchTarget) {
			card.launchTarget = entry.launchTarget;
			const QIcon icon = entry.icon.isNull()
				? style()->standardIcon(QStyle::SP_ComputerIcon)
				: entry.icon;
			card.icon->setPixmap(icon.pixmap(iconSize, iconSize));
		}
		QString displayName = entry.name;
		if (displayName.size() > 13)
			displayName = displayName.left(11) + QStringLiteral("...");
		card.name->setText(displayName);
		card.button->show();
	}
}

void QuickLauncherWindow::toggleVisibility()
{
	if (isVisible()) {
		hide();
		return;
	}
	m_search->clear();
	m_activeCategory = QStringLiteral("Todas");
	for (auto it = m_categoryButtons.constBegin(); it != m_categoryButtons.constEnd(); ++it) {
		it.value()->setProperty("active", it.key() == m_activeCategory);
		it.value()->style()->unpolish(it.value());
		it.value()->style()->polish(it.value());
	}
	m_filterTimer->start();
	centerOnScreen();
	show();
	activateWindow();
	raise();
	m_search->setFocus();
}

void QuickLauncherWindow::centerOnScreen()
{
	QScreen* screen = this->screen();
	if (!screen)
		screen = QGuiApplication::primaryScreen();
	if (!screen)
		return;
	const QRect geometry = screen->availableGeometry();
	move(geometry.center().x() - width() / 2,
		geometry.center().y() - height() / 2);
}

void QuickLauncherWindow::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_Escape) {
		hide();
		return;
	}
	QMainWindow::keyPressEvent(event);
}

void QuickLauncherWindow::focusOutEvent(QFocusEvent* event)
{
	hide();
	QMainWindow::focusOutEvent(event);
}

void QuickLauncherWindow::closeEvent(QCloseEvent* event)
{
	hide();
	event->ignore();
}

void QuickLauncherWindow::showEvent(QShowEvent* event)
{
	QMainWindow::showEvent(event);
	centerOnScreen();
}
