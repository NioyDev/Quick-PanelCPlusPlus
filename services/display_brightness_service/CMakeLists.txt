qt_add_executable(display_brightness_service
	main.cpp
	DisplayBrightnessService.h
	DisplayBrightnessService.cpp
	IDisplayBrightnessBackend.h
	DisplayBrightnessBackendFactory.h
	DisplayBrightnessBackendFactory.cpp
	${PROJECT_SOURCE_DIR}/common/ipc_common/DisplayBrightnessTypes.h
	${PROJECT_SOURCE_DIR}/src/Interfaz/ISystemDisplayBrightness.h
)

target_include_directories(display_brightness_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/common/ipc_common
	${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(display_brightness_service PRIVATE ipc_common Qt6::Core Qt6::Concurrent)

if(WIN32)
	target_sources(display_brightness_service PRIVATE
		platform/windows/DisplayBrightnessBackendWin.h
		platform/windows/DisplayBrightnessBackendWin.cpp
		platform/windows/WinSystemDisplayBrightness.h
		platform/windows/WinSystemDisplayBrightness.cpp
	)
	target_link_libraries(display_brightness_service PRIVATE Dxva2 ole32 oleaut32 wbemuuid)
	target_compile_definitions(display_brightness_service PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
elseif(UNIX AND NOT APPLE)
	target_sources(display_brightness_service PRIVATE
		platform/linux/DisplayBrightnessBackendLinux.h
		platform/linux/DisplayBrightnessBackendLinux.cpp
	)
else()
	message(FATAL_ERROR "Unsupported platform for display_brightness_service")
endif()

target_compile_options(display_brightness_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
