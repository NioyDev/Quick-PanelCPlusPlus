#pragma once

#include <QObject>

#include <optional>

/**
 * Contrato para leer/modificar el brillo de la pantalla principal.
 * Cada plataforma (Windows / Linux) implementa su propia estrategia.
 */
class ISystemDisplayBrightness : public QObject {
    Q_OBJECT

public:
    explicit ISystemDisplayBrightness(QObject* parent = nullptr) : QObject(parent) {}
    ~ISystemDisplayBrightness() override = default;

    virtual bool isAvailable() const = 0;
    virtual std::optional<int> brightnessPercent() const = 0;
    virtual bool setBrightnessPercent(int percent) = 0;

signals:
    void availabilityChanged(bool available, const QString& reason);
    void brightnessChanged(int percent);
};