cmake_minimum_required(VERSION 3.21)
project(waddle VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)

set(WADDLE_APP_ID "io.github.moeMohammad.Waddle")

find_package(Qt6 6.6 REQUIRED COMPONENTS Widgets Network DBus PrintSupport)

# --- MuPDF -------------------------------------------------------------
# Static libraries built by packaging/build-mupdf.sh, so nothing MuPDF-related is needed at
# runtime, and an Arch update of MuPDF can't break Waddle. The API changes between versions.
set(WADDLE_MUPDF_DIR "${CMAKE_SOURCE_DIR}/third_party/mupdf" CACHE PATH "MuPDF source tree built with 'make libs'")
if(NOT EXISTS "${WADDLE_MUPDF_DIR}/build/release/libmupdf.a")
  message(FATAL_ERROR "MuPDF isn't built yet. Run ./packaging/build-mupdf.sh first.")
endif()

set(WADDLE_ICON_SIZES 16 24 32 48 64 128 256 512)
set(WADDLE_ICON_FILES "")
foreach(s IN LISTS WADDLE_ICON_SIZES)
  list(APPEND WADDLE_ICON_FILES "data/icons/hicolor/${s}x${s}/apps/${WADDLE_APP_ID}.png")
endforeach()

# Everything except main() lives in a static library shared with the tests.
add_library(waddle_core STATIC
  src/app/MainWindow.cpp src/app/SingleInstance.cpp src/app/Settings.cpp
  src/app/HelpOverlay.cpp src/app/StartPage.cpp
  src/omarchy/Icons.cpp src/omarchy/Style.cpp src/omarchy/Theme.cpp
  src/app/AboutDialog.cpp src/app/PreferencesDialog.cpp
  src/mupdf/MuContext.cpp src/mupdf/Document.cpp src/mupdf/ReplacementFile.cpp
  src/mupdf/PageText.cpp src/mupdf/RichText.cpp
  src/render/RenderQueue.cpp src/render/PageCache.cpp
  src/view/DocumentTab.cpp src/view/DocumentView.cpp src/view/Sidebar.cpp src/view/SearchBar.cpp
  src/view/AnnotationPane.cpp
  src/tools/AnnotationController.cpp src/tools/AnnotationExport.cpp
  src/tools/MarkupBar.cpp src/tools/StrokeSmoother.cpp src/tools/TextBoxEditor.cpp
  src/tools/SelectionController.cpp src/tools/SearchController.cpp
  src/present/PresentationWindow.cpp
  src/print/DocumentPrinter.cpp src/print/PrintDialog.cpp
)
target_include_directories(waddle_core PUBLIC src)
target_link_libraries(waddle_core PUBLIC Qt6::Widgets Qt6::Network Qt6::DBus Qt6::PrintSupport)
target_compile_options(waddle_core PUBLIC -Wall -Wextra)
target_compile_definitions(waddle_core PUBLIC
  WADDLE_VERSION="${PROJECT_VERSION}"
  WADDLE_APP_ID="${WADDLE_APP_ID}")

target_include_directories(waddle_core SYSTEM PUBLIC "${WADDLE_MUPDF_DIR}/include")
target_link_libraries(waddle_core PUBLIC
  "${WADDLE_MUPDF_DIR}/build/release/libmupdf.a"
  "${WADDLE_MUPDF_DIR}/build/release/libmupdf-third.a"
  m ${CMAKE_DL_LIBS})

add_executable(waddle src/main.cpp)
target_link_libraries(waddle PRIVATE waddle_core)
qt_add_resources(waddle "app_icons" PREFIX "/icons" BASE "data/icons/hicolor" FILES ${WADDLE_ICON_FILES})

option(WADDLE_BUILD_TESTS "Build the Qt Test suite" ON)
if(WADDLE_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  enable_testing()
  add_executable(waddle_tests tests/waddle_tests.cpp)
  target_link_libraries(waddle_tests PRIVATE waddle_core Qt6::Test)
  add_test(NAME waddle_tests COMMAND waddle_tests)
  # An empty platform theme: Omarchy's would open real file dialogs through the portal.
  set_tests_properties(waddle_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=")
  # Pixel alignment again, as on a screen scaled to 125%.
  add_test(NAME fractional_scale COMMAND waddle_tests scrolledPagePixels)
  set_tests_properties(fractional_scale PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_SCALE_FACTOR=1.25")
endif()

# --- Install -------------------------------------------------------------
# The .desktop file uses the absolute binary path so launching works even when
# the install prefix (e.g. ~/.local/bin) is not on the session's PATH.
configure_file(data/${WADDLE_APP_ID}.desktop.in
               ${CMAKE_BINARY_DIR}/${WADDLE_APP_ID}.desktop @ONLY)

install(TARGETS waddle RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_BINARY_DIR}/${WADDLE_APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/${WADDLE_APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(DIRECTORY data/icons/hicolor DESTINATION ${CMAKE_INSTALL_DATADIR}/icons)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/waddle)
