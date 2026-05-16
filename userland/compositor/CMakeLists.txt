cmake_minimum_required(VERSION 3.20)

project(sagami-compositor LANGUAGES CXX)

option(SAGAMI_ENABLE_WLROOTS "Build the wlroots-based Wayland compositor" ON)

add_library(sagami_compositor_core
    src/Window.cpp
    src/WindowManager.cpp
    src/SoftwareRenderer.cpp
)

target_include_directories(sagami_compositor_core
    PUBLIC
        include
)

target_compile_features(sagami_compositor_core PUBLIC cxx_std_20)

add_executable(sagami-compositor-demo
    src/main.cpp
)

target_link_libraries(sagami-compositor-demo
    PRIVATE
        sagami_compositor_core
)

add_library(sagami_native_backend
    src/SagamiNativeBackend.cpp
)

target_include_directories(sagami_native_backend
    PUBLIC
        include
)

target_compile_features(sagami_native_backend PUBLIC cxx_std_20)

add_executable(sagami-backend-probe
    src/sagami_backend_probe.cpp
)

target_link_libraries(sagami-backend-probe
    PRIVATE
        sagami_native_backend
)

if(SAGAMI_ENABLE_WLROOTS)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WLROOTS REQUIRED IMPORTED_TARGET wlroots wayland-server)
    pkg_check_modules(WAYLAND_PROTOCOLS REQUIRED wayland-protocols)
    find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
    pkg_get_variable(WAYLAND_PROTOCOLS_DATADIR wayland-protocols pkgdatadir)

    set(GENERATED_PROTOCOL_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated-protocols)
    set(XDG_SHELL_XML ${WAYLAND_PROTOCOLS_DATADIR}/stable/xdg-shell/xdg-shell.xml)
    set(XDG_SHELL_HEADER ${GENERATED_PROTOCOL_DIR}/xdg-shell-protocol.h)

    add_custom_command(
        OUTPUT ${XDG_SHELL_HEADER}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${GENERATED_PROTOCOL_DIR}
        COMMAND ${WAYLAND_SCANNER} server-header ${XDG_SHELL_XML} ${XDG_SHELL_HEADER}
        DEPENDS ${XDG_SHELL_XML}
        VERBATIM
    )

    add_custom_target(sagami_generated_wayland_protocols
        DEPENDS ${XDG_SHELL_HEADER}
    )

    add_executable(sagami-wlroots-compositor
        src/WlrootsCompositor.cpp
        src/wlroots_main.cpp
    )

    add_dependencies(sagami-wlroots-compositor sagami_generated_wayland_protocols)

    target_include_directories(sagami-wlroots-compositor
        PRIVATE
            include
            ${GENERATED_PROTOCOL_DIR}
    )

    target_compile_definitions(sagami-wlroots-compositor
        PRIVATE
            WLR_USE_UNSTABLE
    )

    target_compile_features(sagami-wlroots-compositor PRIVATE cxx_std_20)

    target_link_libraries(sagami-wlroots-compositor
        PRIVATE
            PkgConfig::WLROOTS
    )
endif()
