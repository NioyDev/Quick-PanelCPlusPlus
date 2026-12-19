#include "CompatWindow.h"
#include "ui_compatwindow.h"
#include <QPixmap>
#include <QGuiApplication>
#include <QScreen>

CompatWindow::CompatWindow(std::shared_ptr<ISystemControl> systemControl, QWidget* parent)
    : QMainWindow(parent)
    , ui(new Ui::CompatWindow)
    , m_systemControl(std::move(systemControl)) {
    ui->setupUi(this);

    // Ventana sin marco, siempre encima de todo y tratada como ventana emergente (Tool)
    this->setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);

    // Temporizador para ocultar automáticamente
    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, &CompatWindow::hide);

    if (m_systemControl) {
        ui->sliderVolume->setValue(m_systemControl->getVolume());
        //updateMediaInfo(m_systemControl->getMediaInfo());
        connect(m_systemControl.get(), &ISystemControl::mediaInfoChanged,
            this, &CompatWindow::updateMediaInfo);
        connect(m_systemControl.get(), &ISystemControl::volumeChanged,
            this, &CompatWindow::updateVolume);
    }

    connect(ui->sliderVolume, &QSlider::valueChanged, this, &CompatWindow::onVolumeSliderChanged);
    connect(ui->btnPrev, &QPushButton::clicked, this, &CompatWindow::onBtnPrevClicked);
    connect(ui->btnPlayPause, &QPushButton::clicked, this, &CompatWindow::onBtnPlayPauseClicked);
    connect(ui->btnNext, &QPushButton::clicked, this, &CompatWindow::onBtnNextClicked);
    connect(ui->btnClose, &QPushButton::clicked, this, &CompatWindow::dismissMediaWindow);
}

CompatWindow::~CompatWindow() {
    delete ui;
}

void CompatWindow::positionTopLeft() {
    QScreen* screen = QGuiApplication::primaryScreen();
    if (screen) {
        QRect screenGeometry = screen->availableGeometry();
        // Ubicar en la esquina superior izquierda con un margen de 20px
        this->move(screenGeometry.x() + 20, screenGeometry.y() + 20);
    }
}

void CompatWindow::showTemporary(int durationMs) {
    positionTopLeft();
    this->show();
    m_hideTimer->start(durationMs);
}

void CompatWindow::closeEvent(QCloseEvent* event) {
    m_mediaWindowDismissed = m_mediaSessionActive;
    hide();
    m_hideTimer->stop();
    event->ignore();
}

void CompatWindow::dismissMediaWindow() {
    m_mediaWindowDismissed = m_mediaSessionActive;
    hide();
    m_hideTimer->stop();
}

void CompatWindow::enterEvent(QEnterEvent* event) {
    // Si el usuario pasa el mouse por encima, cancela el temporizador para que no se cierre mientras interactúa
    m_hideTimer->stop();
    QMainWindow::enterEvent(event);
}

void CompatWindow::leaveEvent(QEvent* event) {
    if (!m_mediaSessionActive)
        m_hideTimer->start(2000);
    QMainWindow::leaveEvent(event);
}

void CompatWindow::onVolumeSliderChanged(int value) {
    if (m_systemControl)
        m_systemControl->setVolume(value);
    if (!m_mediaSessionActive)
        m_hideTimer->start(3000);
}

void CompatWindow::onBtnPrevClicked() {
    if (m_systemControl) m_systemControl->runPlayerctl("previous");
    if (!m_mediaSessionActive) m_hideTimer->start(3000);
}

void CompatWindow::onBtnPlayPauseClicked() {
    if (m_systemControl) m_systemControl->runPlayerctl("play-pause");
    if (!m_mediaSessionActive) m_hideTimer->start(3000);
}

void CompatWindow::onBtnNextClicked() {
    if (m_systemControl) m_systemControl->runPlayerctl("next");
    if (!m_mediaSessionActive) m_hideTimer->start(3000);
}

void CompatWindow::updateMediaInfo(const MediaInfo& info) {
    if (!info.sessionActive) {
        m_mediaSessionActive = false;
        m_mediaWindowDismissed = false;
        hide();
        m_hideTimer->stop();
        return;
    }

    if (!m_mediaSessionActive)
        m_mediaWindowDismissed = false;
    m_mediaSessionActive = true;
    ui->labelTitle->setText(info.title.isEmpty() ? tr("Reproduciendo") : info.title);
    ui->labelArtist->setText(info.artist.isEmpty() ? "Desconocido" : info.artist);

    if (!info.artPath.isEmpty()) {
        ui->labelCover->setPixmap(QPixmap(info.artPath));
    }
    else {
        ui->labelCover->clear();
    }

    if (!m_mediaWindowDismissed) {
        positionTopLeft();
        m_hideTimer->stop();
        show();
    }
}

void CompatWindow::updateVolume(int volume) {
    ui->sliderVolume->blockSignals(true);
    ui->sliderVolume->setValue(volume);
    ui->sliderVolume->blockSignals(false);

    if (m_mediaSessionActive) {
        if (!m_mediaWindowDismissed) {
            positionTopLeft();
            m_hideTimer->stop();
            show();
        }
    } else {
        showTemporary(3000);
    }
}