cmake_minimum_required(VERSION 3.28)

project(QtSimpleApp LANGUAGES CXX)

option(USE_MICROSERVICES "Run extracted modules as local IPC services" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/ui)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(WIN32 OR (UNIX AND NOT APPLE))
    find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core Network Widgets Concurrent)
else()
    message(FATAL_ERROR "Unsupported operating system")
endif()

if(USE_MICROSERVICES)
    add_subdirectory(common/ipc_common)
    add_subdirectory(services/battery_service)
    add_subdirectory(services/bluetooth_service)
    add_subdirectory(services/display_brightness_service)
endif()

set(SOURCES
    src/main.cpp
    src/Factorys/SystemControlFactory.cpp
    src/UI/MainWindow.cpp
    src/UI/CompatWindow.cpp
    src/UI/KeySequenceWindow.cpp
    src/UI/QuickBatteryWindow.cpp
    src/UI/QuickBluetoothWindow.cpp
    src/UI/QuickBrightnessWindow.cpp
    src/UI/ClockCalendarPopupWindow.cpp
    ui/mainwindow.ui
    ui/compatwindow.ui
    ui/keysequencewindow.ui
    ui/quickbatterywindow.ui
    ui/quickbluetoothwindow.ui
    ui/quickbrightnesswindow.ui
    ui/clockcalendarpopupwindow.ui
)

set(HEADERS
    src/Interfaz/ISystemControl.h
    src/Interfaz/ISystemKey.h
    src/Factorys/SystemControlFactory.h
    src/Factorys/SystemDisplayBrightnessFactory.h
    src/UI/MainWindow.h
    src/UI/CompatWindow.h
    src/UI/KeySequenceWindow.h
    src/UI/QuickBatteryWindow.h
    src/UI/QuickBluetoothWindow.h
    src/UI/QuickBrightnessWindow.h
    src/UI/ClockCalendarPopupWindow.h
)

if(WIN32)
    list(APPEND SOURCES src/UtilsWidgets/SystemControl/WinSystemControl.cpp)
    list(APPEND HEADERS src/UtilsWidgets/SystemControl/WinSystemControl.h)
    list(APPEND HEADERS src/UtilsWidgets/SystemKey/WinSystemKey.h)
    list(APPEND SOURCES src/UtilsWidgets/SystemKey/WinSystemKey.cpp)
    list(APPEND HEADERS src/UtilsWidgets/SystemDateTime/WinSystemDateTimeSettingsLauncher.h)
    list(APPEND SOURCES src/UtilsWidgets/SystemDateTime/WinSystemDateTimeSettingsLauncher.cpp)
    add_compile_definitions(
        _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
elseif(UNIX AND NOT APPLE)
    list(APPEND SOURCES src/UtilsWidgets/SystemControl/LinuxSystemControl.cpp)
    list(APPEND HEADERS src/UtilsWidgets/SystemControl/LinuxSystemControl.h)
    list(APPEND HEADERS src/UtilsWidgets/SystemKey/LinuxSystemKey.h)
    list(APPEND SOURCES src/UtilsWidgets/SystemKey/LinuxSystemKey.cpp)
    list(APPEND HEADERS src/UtilsWidgets/SystemDateTime/LinuxSystemDateTimeSettingsLauncher.h)
    list(APPEND SOURCES src/UtilsWidgets/SystemDateTime/LinuxSystemDateTimeSettingsLauncher.cpp)
else()
    message(FATAL_ERROR "Unsupported operating system")
endif()

list(APPEND HEADERS
    src/Interfaz/ISystemBattery.h
    src/Interfaz/ISystemDisplayBrightness.h
)
if(USE_MICROSERVICES)
    list(APPEND SOURCES
        ui/app_ui/BatteryServiceProxy.cpp
        ui/app_ui/BluetoothServiceProxy.cpp
        ui/app_ui/DisplayBrightnessServiceProxy.cpp
        ui/app_ui/ServiceManager.cpp
    )
    list(APPEND HEADERS
        ui/app_ui/BatteryServiceProxy.h
        ui/app_ui/DisplayBrightnessServiceProxy.h
        ui/app_ui/BluetoothServiceProxy.h
        ui/app_ui/ServiceManager.h
    )
else()
    if(WIN32)
        list(APPEND SOURCES services/bluetooth_service/platform/windows/WinSystemBluetoothControl.cpp)
        list(APPEND HEADERS services/bluetooth_service/platform/windows/WinSystemBluetoothControl.h)
        list(APPEND SOURCES services/display_brightness_service/platform/windows/WinSystemDisplayBrightness.cpp)
        list(APPEND HEADERS services/display_brightness_service/platform/windows/WinSystemDisplayBrightness.h)
    else()
        list(APPEND SOURCES services/bluetooth_service/platform/linux/LinuxSystemBluetoothControl.cpp)
        list(APPEND HEADERS services/bluetooth_service/platform/linux/LinuxSystemBluetoothControl.h)
        list(APPEND SOURCES src/UtilsWidgets/SystemDisplayBrightness/LinuxSystemDisplayBrightness.cpp)
        list(APPEND HEADERS src/UtilsWidgets/SystemDisplayBrightness/LinuxSystemDisplayBrightness.h)
    endif()
    if(WIN32)
        list(APPEND SOURCES services/battery_service/platform/windows/WinSystemBattery.cpp)
        list(APPEND HEADERS services/battery_service/platform/windows/WinSystemBattery.h)
    else()
        list(APPEND SOURCES src/UtilsWidgets/SystemBattery/LinuxSystemBattery.cpp)
        list(APPEND HEADERS src/UtilsWidgets/SystemBattery/LinuxSystemBattery.h)
    endif()
endif()

if(WIN32)
    add_executable(${PROJECT_NAME} WIN32
        ${SOURCES}
        ${HEADERS}
        src/UI/ToggleSwitch.h
        src/UI/ToggleSwitch.cpp
    )
else()
    add_executable(${PROJECT_NAME}
        ${SOURCES}
        ${HEADERS}
        src/UI/ToggleSwitch.h
        src/UI/ToggleSwitch.cpp
    )
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    src
    ui
    common/ipc_common
    services/display_brightness_service
    services/bluetooth_service
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Widgets Qt6::Concurrent)
target_compile_options(${PROJECT_NAME} PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)

if(USE_MICROSERVICES)
    target_link_libraries(${PROJECT_NAME} PRIVATE ipc_common)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        USE_MICROSERVICES
        APP_EXECUTABLE_SUFFIX=\"${CMAKE_EXECUTABLE_SUFFIX}\"
    )
    add_dependencies(${PROJECT_NAME} battery_service bluetooth_service display_brightness_service)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
if(USE_MICROSERVICES)
    set_target_properties(battery_service bluetooth_service display_brightness_service PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
endif()

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        WindowsApp
        Dxva2
        ole32
        oleaut32
        wbemuuid
    )
    if(NOT USE_MICROSERVICES)
        target_link_libraries(${PROJECT_NAME} PRIVATE Bthprops Setupapi)
    endif()

    get_filename_component(QT_INSTALL_DIR "${Qt6_DIR}/../../.." ABSOLUTE)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${QT_INSTALL_DIR}/bin")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E env "PATH=${QT_INSTALL_DIR}/bin;$ENV{PATH}"
                    ${WINDEPLOYQT_EXECUTABLE}
                    $<$<CONFIG:Debug>:--debug>
                    $<$<CONFIG:Release>:--release>
                    --no-compiler-runtime
                    $<TARGET_FILE:${PROJECT_NAME}>
            COMMENT "Deploying Qt runtime once to the shared executable directory"
        )
    endif()
endif()
