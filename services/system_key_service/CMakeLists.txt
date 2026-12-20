qt_add_executable(system_key_service
	main.cpp
	SystemKeyService.h
	SystemKeyService.cpp
	ISystemKeyBackend.h
	SystemKeyBackendFactory.h
	${PROJECT_SOURCE_DIR}/common/ipc_common/SystemKeyTypes.h
)

target_include_directories(system_key_service PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/common/ipc_common
)
target_link_libraries(system_key_service PRIVATE ipc_common Qt6::Core Qt6::Gui)

if(WIN32)
	target_sources(system_key_service PRIVATE
		platform/windows/SystemKeyBackendWin.h
		platform/windows/SystemKeyBackendWin.cpp
	)
	target_link_libraries(system_key_service PRIVATE User32)
	target_compile_definitions(system_key_service PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
elseif(UNIX AND NOT APPLE)
	find_package(X11 REQUIRED)
	target_sources(system_key_service PRIVATE
		platform/linux/SystemKeyBackendLinux.h
		platform/linux/SystemKeyBackendLinux.cpp
	)
	target_link_libraries(system_key_service PRIVATE X11::X11)
else()
	message(FATAL_ERROR "Unsupported platform for system_key_service")
endif()

target_compile_options(system_key_service PRIVATE
	$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive-;/Zc:__cplusplus;/utf-8;/EHsc>
	$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
