cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS mínimo")
project(GLight VERSION 1.7.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  # Runtime estático: el .exe funciona sin instalar Visual C++ Redistributable.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/utf-8)
endif()

set(GLIGHT_JUCE_DIR "" CACHE PATH "Carpeta local de JUCE (opcional)")
if(GLIGHT_JUCE_DIR)
  add_subdirectory(${GLIGHT_JUCE_DIR} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(GLightData SOURCES
  Assets/library.json.gz Assets/logo-mark.png
  Assets/fonts/SpaceGrotesk-Regular.ttf Assets/fonts/SpaceGrotesk-Medium.ttf Assets/fonts/SpaceGrotesk-Bold.ttf
  Assets/fonts/JetBrainsMono-Medium.ttf)

set(GLIGHT_CORE Source/Core.cpp Source/Library.cpp Source/Song.cpp Source/Formats.cpp Source/Show.cpp Source/Net.cpp Source/Web.cpp Source/Usb.cpp Source/SerialLinux.cpp)

juce_add_gui_app(GLight
  PRODUCT_NAME "G-Light"
  VERSION ${PROJECT_VERSION}
  COMPANY_NAME "grobotcr"
  BUNDLE_ID "com.grobotcr.glight"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/G-Light.png"
  ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/G-Light.png")
target_sources(GLight PRIVATE ${GLIGHT_CORE} Source/Main.cpp Source/MainComponent.cpp Source/Dialogs.cpp Source/Pages.cpp Source/PatchPage.cpp Source/CustomFixture.cpp Source/Mixer.cpp Source/Sound.cpp Source/Controls.cpp)
target_compile_definitions(GLight PRIVATE
  JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:GLight,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:GLight,JUCE_VERSION>"
  JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(GLight PRIVATE
  GLightData juce::juce_gui_extra juce::juce_audio_utils juce::juce_osc juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

include(CTest)
if(BUILD_TESTING)
  juce_add_console_app(GLightTests PRODUCT_NAME "GLightTests")
  target_sources(GLightTests PRIVATE ${GLIGHT_CORE} tests/CoreTests.cpp)
  target_compile_definitions(GLightTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 GLIGHT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(GLightTests PRIVATE juce::juce_audio_formats juce::juce_recommended_config_flags)
  add_test(NAME core COMMAND GLightTests)
endif()
