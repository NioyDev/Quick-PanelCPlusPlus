#include "LinuxSystemBluetoothControl.h"

#include "BluetoothBackendFactory.h"


#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QThread>

#include <utility>

bool LinuxSystemBluetoothControl::runBluetoothctl(const QStringList& args, QString* output, int timeoutMs) const
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(env);
    process.start(QStringLiteral("bluetoothctl"), args);

    if (!process.waitForStarted(2000))
        return false;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(500);
        return false;
    }

    const QByteArray standardOutput = process.readAllStandardOutput();
    if (output)
        *output = QString::fromUtf8(standardOutput);
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

BluetoothSnapshot LinuxSystemBluetoothControl::readSnapshot()
{
    BluetoothSnapshot snapshot;
    QString output;
    if (!runBluetoothctl({QStringLiteral("show")}, &output)) {
        snapshot.reason = QStringLiteral("bluetoothctl or the BlueZ service is unavailable");
        return snapshot;
    }
    if (!output.contains(QStringLiteral("Controller "))) {
        snapshot.reason = QStringLiteral("No Bluetooth controller is available");
        return snapshot;
    }

    snapshot.available = true;
    snapshot.powered = output.contains(QStringLiteral("Powered: yes"));
    snapshot.devices = knownDevices();
    return snapshot;
}

bool LinuxSystemBluetoothControl::isPowered()
{
    const BluetoothSnapshot snapshot = readSnapshot();
    return snapshot.available && snapshot.powered;
}

bool LinuxSystemBluetoothControl::setPowered(bool enabled)
{
    return runBluetoothctl({QStringLiteral("power"), enabled ? QStringLiteral("on") : QStringLiteral("off")});
}

QStringList LinuxSystemBluetoothControl::connectedMacs() const
{
    QString output;
    QStringList macs;
    if (!runBluetoothctl({QStringLiteral("devices"), QStringLiteral("Connected")}, &output))
        return macs;

    for (const QString& line : output.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 2 && parts.first() == QLatin1String("Device"))
            macs.append(parts.at(1).toUpper());
    }
    return macs;
}

QList<BluetoothDeviceInfo> LinuxSystemBluetoothControl::knownDevices()
{
    QList<BluetoothDeviceInfo> devices;
    const QStringList connectedList = connectedMacs();
    const QSet<QString> connected(connectedList.cbegin(), connectedList.cend());

    QString output;
    if (!runBluetoothctl({QStringLiteral("devices")}, &output))
        return devices;

    for (const QString& line : output.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() < 3 || parts.first() != QLatin1String("Device"))
            continue;

        BluetoothDeviceInfo info;
        info.mac = parts.at(1).toUpper();
        info.name = parts.mid(2).join(QLatin1Char(' '));
        info.connected = connected.contains(info.mac);
        devices.append(std::move(info));
    }
    return devices;
}

bool LinuxSystemBluetoothControl::connectDevice(const QString& mac)
{
    return runBluetoothctl({QStringLiteral("connect"), mac}, nullptr, 20000);
}

bool LinuxSystemBluetoothControl::disconnectDevice(const QString& mac)
{
    return runBluetoothctl({QStringLiteral("disconnect"), mac}, nullptr, 10000);
}

bool LinuxSystemBluetoothControl::openBluetoothSettings()
{
    return QProcess::startDetached(QStringLiteral("blueman-manager"), {});
}

bool LinuxSystemBluetoothControl::restartAdapter()
{
    if (!setPowered(false))
        return false;
    QThread::msleep(300);
    return setPowered(true);
}

std::unique_ptr<IBluetoothBackend> createBluetoothBackend()
{
    return std::make_unique<LinuxSystemBluetoothControl>();
}
