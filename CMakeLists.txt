cmake_minimum_required(VERSION 3.21)
project(etikett VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Svg Test)
find_package(ZXing 3 REQUIRED)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB etikett_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM etikett_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(etikett_core STATIC ${etikett_sources})
target_include_directories(etikett_core PUBLIC src)
target_link_libraries(etikett_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Svg
  ZXing::ZXing)
target_compile_definitions(etikett_core PUBLIC ETIKETT_VERSION="${PROJECT_VERSION}")
target_compile_options(etikett_core PUBLIC -Wall -Wextra)

add_executable(etikett src/main.cpp src/resources.qrc)
target_link_libraries(etikett PRIVATE etikett_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(etikett_tests tests/etikett_tests.cpp src/resources.qrc)
target_link_libraries(etikett_tests PRIVATE etikett_core Qt6::Test)
target_compile_definitions(etikett_tests PRIVATE ETIKETT_SETS="${CMAKE_SOURCE_DIR}/sets")
add_dependencies(etikett_tests etikett)
add_test(NAME etikett_tests COMMAND etikett_tests)
set_tests_properties(etikett_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS etikett RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/etikett.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/etikett.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES share/etikett.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
install(FILES LICENSE licenses/lucide.txt licenses/omarchy.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/etikett)

# So that a double click on a label opens it here. pacman does this by itself
# for a package, which is installed with DESTDIR.
install(CODE [[
  if(NOT DEFINED ENV{DESTDIR})
    execute_process(COMMAND update-mime-database ${CMAKE_INSTALL_PREFIX}/share/mime ERROR_QUIET)
    execute_process(COMMAND update-desktop-database ${CMAKE_INSTALL_PREFIX}/share/applications ERROR_QUIET)
  endif()
]])
