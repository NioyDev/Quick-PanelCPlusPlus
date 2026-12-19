# Quick Panel C ++

## Característica Y Componentes Del Panel.

- Quick Panel Lateral Izquierdo.
    - Menu
    - Aplicación En Ejecución y Ancladas.

- Quick Panel Lateral Derecho.
    - Volumen
    - Bluetooth
    - Brillo
    - Wifi
    - Batería
    - Fecha y Hora
    - Botón de Acciones del Sistema
## Cómo Compilar y Ejecutar

Este proyecto está construido con C++ y **Qt**, por lo que es multiplataforma.

### En Linux
Para compilar y probar rápidamente en la terminal:

1. Compilar el proyecto:
   ```bash
   make
   ```
2. Ejecutar la aplicación:
   ```bash
   ./main
   ```

### En Windows (Qt 6.8.3, MSVC)

Configure y compile con el preset de Visual Studio 2026:

```powershell
cmake --preset windows-vs2026-debug
cmake --build --preset windows-vs2026-debug
```

La UI inicia `battery_service.exe`, `bluetooth_service.exe` y
`display_brightness_service.exe` desde su misma carpeta de salida y se conecta
a ellos por `QLocalSocket`; Bluetooth y batería no requieren package identity
ni empaquetado. Cada servicio conserva la misma interfaz IPC en ambas
plataformas. En Windows, Bluetooth usa el backend existente de WinRT/Win32,
batería usa Win32 y brillo usa WMI/DDC. En Linux, Bluetooth usa BlueZ a través
de `bluetoothctl`, batería usa UPower y power-profiles-daemon mediante QtDBus,
y brillo usa `/sys/class/backlight` (que requiere permiso de escritura).

El código original en proceso se conserva para la transición; configure con
`-DUSE_MICROSERVICES=OFF` para usar esos backends monolíticos. El calendario
visual continúa usando `QCalendarWidget` en la UI. La configuración de Windows
se compila con:

```powershell
cmake --preset windows-vs2026-debug
cmake --build --preset windows-vs2026-debug
```
