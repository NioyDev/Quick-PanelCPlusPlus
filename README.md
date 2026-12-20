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

La UI supervisa `system_key_service.exe`, `battery_service.exe`,
`bluetooth_service.exe`, `display_brightness_service.exe`, `control_service.exe` y
`date_time_settings_service.exe` en la misma carpeta de salida y se conecta
mediante `QLocalSocket`. Ninguno requiere package identity.
En Windows, batería usa Win32, brillo WMI/DDC y Control consulta GSMTC para
sesiones multimedia y WASAPI para el volumen maestro del dispositivo. En Linux,
batería usa UPower/power-profiles-daemon mediante QtDBus, brillo usa
`/sys/class/backlight` y Control usa MPRIS (`playerctl`) más el volumen del sink
default (`pactl`). System Key usa `RegisterHotKey` y `SystemParametersInfo` en
Windows; en Linux usa X11 para el atajo global y herramientas Xfce/XKB para los
ajustes de teclado. Bluetooth usa las integraciones documentadas en su backend
por plataforma. Linux está configurado como destino futuro y no se valida en
esta fase.

El Quick Launcher usa Qt 6 y se integra dentro de la UI: busca aplicaciones,
filtra por categorías y se abre con el botón `≡` o con `Ctrl+K` en Windows y
`Super+K` en Linux. En Windows descubre accesos directos del Menú Inicio y Escritorio y programas
registrados en Windows (incluidas las claves App Paths de 32 y 64 bits). No
muestra ejecutables ni archivos sueltos en la lista inicial; al escribir al
menos tres caracteres consulta Windows Search (`SystemIndex`) para encontrar
aplicaciones indexadas, incluidas las empaquetadas, y resuelve estas últimas
mediante AppsFolder. La búsqueda se ejecuta en segundo plano; depende de que
Windows Search tenga indexada la ubicación. El filtrado empieza tras 50 ms sin
escritura para mantener la UI receptiva.
En Linux lee entradas
`.desktop` de

`~/.local/share/applications`, `/usr/share/applications` y
`/usr/local/share/applications`. Linux permanece implementado pero no validado.

Los módulos migrados se ejecutan mediante servicios locales; no existe el
modo monolítico `USE_MICROSERVICES=OFF`. El calendario visual continúa usando
`QCalendarWidget` en la UI; la apertura de los ajustes del sistema se ejecuta
en `date_time_settings_service` y el popup solo se cierra tras confirmar que
el lanzador del SO se inició. El panel multimedia permanece visible tanto al
reproducir como al pausar; se oculta al detenerse o cerrarse la sesión, y se
puede cerrar manualmente con el botón `×`. La configuración de Windows se compila con:

```powershell
cmake --preset windows-vs2026-debug
cmake --build --preset windows-vs2026-debug
```
