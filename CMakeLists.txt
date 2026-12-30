cmake_minimum_required(VERSION 3.20)
project(starfall-settings VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)
include(CTest)
include(CheckIPOSupported)

check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if(ipo_supported AND CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(KF6WindowSystem REQUIRED)
find_package(ZLIB REQUIRED)

add_library(starfall-core STATIC
    src/ConfigBackend.cpp
    src/ConfigBackend.h
)

target_link_libraries(starfall-core PUBLIC
    Qt6::Widgets
    Qt6::DBus
    ZLIB::ZLIB
)

target_compile_options(starfall-core PRIVATE
    -Os -Wall -Wextra -ffunction-sections -fdata-sections
)

add_executable(starfall-settings
    src/main.cpp
    src/MainWindow.cpp
    src/Widgets.h
    src/MainWindow.h
    assets/resources.qrc
)

target_link_libraries(starfall-settings PRIVATE
    starfall-core
    KF6::WindowSystem
)

target_compile_options(starfall-settings PRIVATE
    -Os -Wall -Wextra -ffunction-sections -fdata-sections
)

target_link_options(starfall-settings PRIVATE
    -Wl,--gc-sections
    $<$<CONFIG:Release>:-s>
)

install(TARGETS starfall-settings
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES assets/starfall-settings.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)
install(FILES assets/starfall-settings.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
)
install(FILES assets/starfall-settings.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES themes/THEME_AUTHORING_GUIDE.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/starfall-settings
)
install(DIRECTORY themes/starfall-midnight
    DESTINATION ${CMAKE_INSTALL_DATADIR}/starfall-settings/themes
)

if(BUILD_TESTING)
    find_package(Qt6 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        add_executable(test_config_backend tests/test_config_backend.cpp)
        target_link_libraries(test_config_backend PRIVATE
            starfall-core
            Qt6::Test
        )
        target_compile_options(test_config_backend PRIVATE -Wall -Wextra)
        add_test(NAME test_config_backend COMMAND test_config_backend)
    endif()
endif()
