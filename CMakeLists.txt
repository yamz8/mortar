cmake_minimum_required(VERSION 3.21)
project(mortar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB mortar_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM mortar_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(mortar_core STATIC ${mortar_sources})
target_include_directories(mortar_core PUBLIC src)
target_link_libraries(mortar_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(mortar_core PUBLIC -Wall -Wextra)

add_executable(mortar src/main.cpp src/resources.qrc)
target_link_libraries(mortar PRIVATE mortar_core)

enable_testing()
add_executable(mortar_tests tests/main.cpp tests/mortar_tests.cpp tests/window_tests.cpp src/resources.qrc)
target_include_directories(mortar_tests PRIVATE tests)
target_compile_definitions(mortar_tests PRIVATE MORTAR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(mortar_tests PRIVATE mortar_core Qt6::Test)
add_test(NAME mortar_tests COMMAND mortar_tests)
set_tests_properties(mortar_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")

include(GNUInstallDirs)
install(TARGETS mortar RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES pkgbuild/mortar.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
install(FILES pkgbuild/mortar.svg DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)
install(FILES pkgbuild/mortar.xml DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/mime/packages)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/mortar)
