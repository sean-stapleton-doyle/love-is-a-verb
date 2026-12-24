cmake_minimum_required(VERSION 3.22)

# ---------------------------------------------------------------------------
# The plugin's identity. scripts/rename.py rewrites this block; edit it by
# hand if you prefer. PLUGIN_TARGET is the CMake target and must not contain
# spaces. The manufacturer code needs at least one upper-case letter, and the
# plugin code must be unique within your company: both are four characters.
# PLUGIN_KIND is effect, instrument or midi-effect (see below).
# ---------------------------------------------------------------------------
set(PLUGIN_TARGET            "LoveIsAVerb")
set(PLUGIN_PRODUCT_NAME      "Love Is A Verb")
set(PLUGIN_COMPANY           "Sean Stapleton Doyle")
set(PLUGIN_BUNDLE_ID         "com.seanstapletondoyle.loveisaverb")
set(PLUGIN_MANUFACTURER_CODE "Ssdo")
set(PLUGIN_CODE              "Liv1")
set(PLUGIN_VERSION           "0.1.0")
set(PLUGIN_KIND              "effect")

project(${PLUGIN_TARGET} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS YES)

option(COPY_PLUGINS "Install the plugins into the user plug-in folders after each build" ON)
option(DEV_SERVER "In Debug builds, show the Vite dev server's page when it is running" ON)

# Keep fetched dependencies (JUCE) outside the build folder, so a clean build
# doesn't clone JUCE again. An existing CPM_SOURCE_CACHE wins.
if(NOT DEFINED CPM_SOURCE_CACHE AND NOT DEFINED ENV{CPM_SOURCE_CACHE})
    set(CPM_SOURCE_CACHE "${CMAKE_CURRENT_SOURCE_DIR}/.cpm" CACHE PATH "CPM dependency cache")
endif()

include(cmake/CPM.cmake)

CPMAddPackage(
    NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)

# ---------------------------------------------------------------------------
# The page (ui/) and its embedding
#
# The `ui` target runs `pnpm install` and `pnpm build` whenever a page source
# changes, writing ui/dist. juce_add_binary_data turns every file in ui/dist
# into a byte array that the editor serves to its WebView, so no web server
# runs at runtime.
#
# The list of dist files is read when CMake configures. If ui/dist is empty
# then, the page is built at configure time so the list isn't empty. A file
# the page adds later (a font, an image) is picked up by the next build, when
# CONFIGURE_DEPENDS notices the folder changed.
# ---------------------------------------------------------------------------
set(UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui")

# On Windows, pnpm's folder can also hold an extensionless shell script
# named pnpm, which Windows can't run, so look for the .cmd and .exe first.
if(WIN32)
    find_program(PNPM_EXECUTABLE NAMES pnpm.cmd pnpm.exe pnpm REQUIRED)
else()
    find_program(PNPM_EXECUTABLE NAMES pnpm REQUIRED)
endif()

if(NOT EXISTS "${UI_DIR}/dist/index.html")
    message(STATUS "ui/dist is empty: building the page")
    execute_process(COMMAND "${PNPM_EXECUTABLE}" install --frozen-lockfile
                    WORKING_DIRECTORY "${UI_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${PNPM_EXECUTABLE}" build
                    WORKING_DIRECTORY "${UI_DIR}" COMMAND_ERROR_IS_FATAL ANY)
endif()

file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS
    "${UI_DIR}/src/*"
    "${UI_DIR}/public/*")
list(APPEND UI_SOURCES
    "${UI_DIR}/index.html"
    "${UI_DIR}/package.json"
    "${UI_DIR}/pnpm-lock.yaml"
    "${UI_DIR}/vite.config.ts"
    "${UI_DIR}/tsconfig.json")

file(GLOB UI_DIST_FILES CONFIGURE_DEPENDS "${UI_DIR}/dist/*")

set(UI_STAMP "${CMAKE_CURRENT_BINARY_DIR}/ui.stamp")

# BYPRODUCTS tells Ninja that this command rewrites the dist files, so the
# embedded copy is regenerated in the same build rather than the next one.
add_custom_command(
    OUTPUT "${UI_STAMP}"
    BYPRODUCTS ${UI_DIST_FILES}
    COMMAND "${PNPM_EXECUTABLE}" install --frozen-lockfile
    COMMAND "${PNPM_EXECUTABLE}" build
    COMMAND "${CMAKE_COMMAND}" -E touch "${UI_STAMP}"
    WORKING_DIRECTORY "${UI_DIR}"
    DEPENDS ${UI_SOURCES}
    COMMENT "Building the page (pnpm build)"
    VERBATIM)

add_custom_target(ui DEPENDS "${UI_STAMP}")

juce_add_binary_data(WebAssets SOURCES ${UI_DIST_FILES})
add_dependencies(WebAssets ui)

# ---------------------------------------------------------------------------
# The plugin kind sets JUCE's flags. The C++ reads them through JUCE's
# JucePlugin_IsSynth and JucePlugin_IsMidiEffect macros, so changing the kind
# needs no code changes (see Source/PluginProcessor.cpp):
#
#   effect       stereo in and out; processes audio
#   instrument   stereo out, MIDI in; plays notes
#   midi-effect  no audio, MIDI in and out; changes MIDI
# ---------------------------------------------------------------------------
if(PLUGIN_KIND STREQUAL "effect")
    set(KIND_IS_SYNTH FALSE)
    set(KIND_MIDI_IN FALSE)
    set(KIND_MIDI_OUT FALSE)
    set(KIND_IS_MIDI_EFFECT FALSE)
elseif(PLUGIN_KIND STREQUAL "instrument")
    set(KIND_IS_SYNTH TRUE)
    set(KIND_MIDI_IN TRUE)
    set(KIND_MIDI_OUT FALSE)
    set(KIND_IS_MIDI_EFFECT FALSE)
elseif(PLUGIN_KIND STREQUAL "midi-effect")
    set(KIND_IS_SYNTH FALSE)
    set(KIND_MIDI_IN TRUE)
    set(KIND_MIDI_OUT TRUE)
    set(KIND_IS_MIDI_EFFECT TRUE)
else()
    message(FATAL_ERROR "PLUGIN_KIND is \"${PLUGIN_KIND}\": use effect, instrument or midi-effect")
endif()

message(STATUS "Plugin: ${PLUGIN_PRODUCT_NAME} (${PLUGIN_KIND})")

# ---------------------------------------------------------------------------
# The plugin
# ---------------------------------------------------------------------------
juce_add_plugin(${PLUGIN_TARGET}
    PRODUCT_NAME                "${PLUGIN_PRODUCT_NAME}"
    COMPANY_NAME                "${PLUGIN_COMPANY}"
    BUNDLE_ID                   "${PLUGIN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE    "${PLUGIN_MANUFACTURER_CODE}"
    PLUGIN_CODE                 "${PLUGIN_CODE}"
    FORMATS                     VST3 AU Standalone
    IS_SYNTH                    ${KIND_IS_SYNTH}
    NEEDS_MIDI_INPUT            ${KIND_MIDI_IN}
    NEEDS_MIDI_OUTPUT           ${KIND_MIDI_OUT}
    IS_MIDI_EFFECT              ${KIND_IS_MIDI_EFFECT}
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${COPY_PLUGINS}
    NEEDS_WEBVIEW2              TRUE)

# The plugin's own sources. The test app compiles them too (see below).
set(PLUGIN_SOURCES
    Source/Parameters.cpp
    Source/PluginProcessor.cpp
    Source/SineSynth.cpp
    Source/PluginEditor.cpp
    Source/editor/Resources.cpp
    Source/editor/WebBindings.cpp
    Source/editor/AuditionBindings.cpp
    Source/audition/Audition.cpp
    Source/audition/Render.cpp)

target_sources(${PLUGIN_TARGET} PRIVATE ${PLUGIN_SOURCES})

# JUCE settings the plugin's code needs. The test app compiles the same code,
# so it uses this list too: a setting missing there breaks only some platforms
# (without the WebView2 one, Windows has no resource provider).
set(PLUGIN_DEFINITIONS
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_compile_definitions(${PLUGIN_TARGET}
    PUBLIC
        ${PLUGIN_DEFINITIONS}
    PRIVATE
        # Debug builds look for `pnpm dev` (see Source/PluginEditor.cpp).
        $<$<AND:$<CONFIG:Debug>,$<BOOL:${DEV_SERVER}>>:WEBVIEW_DEV_SERVER=1>)

target_link_libraries(${PLUGIN_TARGET}
    PRIVATE
        WebAssets
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Tests: one console app, run by ctest once per category. The categories are
# juce::UnitTest categories; `PluginTests` with no argument runs them all.
# ---------------------------------------------------------------------------
enable_testing()

juce_add_console_app(PluginTests
    PRODUCT_NAME   "PluginTests"
    NEEDS_WEBVIEW2 TRUE)

target_sources(PluginTests
    PRIVATE
        tests/Main.cpp
        tests/RenderTests.cpp
        tests/InstrumentTests.cpp
        tests/MidiEffectTests.cpp
        tests/BindingTests.cpp
        tests/ResourceTests.cpp
        tests/DspTests.cpp
        tests/GranularTests.cpp
        tests/SpectralTests.cpp
        tests/AmbientTests.cpp
        tests/LineMotionTests.cpp
        tests/LfoTests.cpp
        tests/LfoRenderTests.cpp
        tests/ExpanseTests.cpp
        tests/ExpanseStyleTests.cpp
        tests/TapTests.cpp
        tests/AuditionTests.cpp
        tests/TapeEchoTests.cpp)

# The test app compiles the plugin's sources itself instead of linking the
# plugin target: that target passes on plugin-only settings (such as
# JUCE_STANDALONE_APPLICATION) that clash with a console app's.
target_sources(PluginTests PRIVATE ${PLUGIN_SOURCES})

target_compile_definitions(PluginTests
    PRIVATE
        JucePlugin_Name="${PLUGIN_PRODUCT_NAME}"
        # The kind macros JUCE gives the plugin target, for the same kind.
        JucePlugin_IsSynth=$<BOOL:${KIND_IS_SYNTH}>
        JucePlugin_WantsMidiInput=$<BOOL:${KIND_MIDI_IN}>
        JucePlugin_ProducesMidiOutput=$<BOOL:${KIND_MIDI_OUT}>
        JucePlugin_IsMidiEffect=$<BOOL:${KIND_IS_MIDI_EFFECT}>
        ${PLUGIN_DEFINITIONS}
        UI_DIST_DIR="${UI_DIR}/dist")

target_link_libraries(PluginTests
    PRIVATE
        WebAssets
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

foreach(category render bindings resources dsp audition)
    add_test(NAME ${category} COMMAND PluginTests ${category})
endforeach()
