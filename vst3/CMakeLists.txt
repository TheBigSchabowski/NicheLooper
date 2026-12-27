cmake_minimum_required(VERSION 3.20)
project(NicheLooperVST3 VERSION 1.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)

set(NATIVE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../native")
set(VST3_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/vst3sdk")
set(DRUMS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src/main/resources/drums")
set(GENERATED_DRUMS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/DrumSamplesData.h")

add_custom_command(
    OUTPUT "${GENERATED_DRUMS_H}"
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/gen_drums.py" "${DRUMS_DIR}" "${GENERATED_DRUMS_H}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/gen_drums.py"
        "${DRUMS_DIR}/kick.raw"
        "${DRUMS_DIR}/snare.raw"
        "${DRUMS_DIR}/hat.raw"
    COMMENT "Generating DrumSamplesData.h from embedded drum samples"
)
add_custom_target(generate_drums DEPENDS "${GENERATED_DRUMS_H}")

# ---- Core C++ unit tests ----
add_executable(looper_engine_test
    tests/looper_engine_test.cpp
    "${NATIVE_DIR}/LooperEngine.cpp"
    "${NATIVE_DIR}/RhythmSection.cpp"
    "${NATIVE_DIR}/DrumGate.cpp"
)
target_include_directories(looper_engine_test PRIVATE "${NATIVE_DIR}")
target_compile_options(looper_engine_test PRIVATE -Wall -Wextra -O2)

# ---- VST3 SDK sources (compiled without noisy upstream warnings) ----
set(VST3_SDK_SOURCES
    "${VST3_SDK_DIR}/pluginterfaces/base/conststringtable.cpp"
    "${VST3_SDK_DIR}/pluginterfaces/base/coreiids.cpp"
    "${VST3_SDK_DIR}/pluginterfaces/base/funknown.cpp"
    "${VST3_SDK_DIR}/pluginterfaces/base/ustring.cpp"
    "${VST3_SDK_DIR}/base/source/baseiids.cpp"
    "${VST3_SDK_DIR}/base/source/fbuffer.cpp"
    "${VST3_SDK_DIR}/base/source/fdebug.cpp"
    "${VST3_SDK_DIR}/base/source/fobject.cpp"
    "${VST3_SDK_DIR}/base/source/fstreamer.cpp"
    "${VST3_SDK_DIR}/base/source/fstring.cpp"
    "${VST3_SDK_DIR}/base/source/timer.cpp"
    "${VST3_SDK_DIR}/base/source/updatehandler.cpp"
    "${VST3_SDK_DIR}/base/thread/source/fcondition.cpp"
    "${VST3_SDK_DIR}/base/thread/source/flock.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/main/linuxmain.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/main/pluginfactory.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/common/commoniids.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/common/commonstringconvert.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/common/memorystream.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/common/pluginview.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/common/threadchecker_linux.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/utility/stringconvert.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstaudioeffect.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstbus.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstcomponent.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstcomponentbase.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstinitiids.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstparameters.cpp"
    "${VST3_SDK_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.cpp"
)
set_source_files_properties(${VST3_SDK_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")

set(PLUGIN_OWN_SOURCES
    NicheLooperEntry.cpp
    NicheLooperPlugin.cpp
    NicheLooperView.cpp
    "${NATIVE_DIR}/LooperEngine.cpp"
    "${NATIVE_DIR}/RhythmSection.cpp"
    "${NATIVE_DIR}/DrumGate.cpp"
)
set_source_files_properties(${PLUGIN_OWN_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

set(VST3_BUNDLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/NicheLooper.vst3")
set(VST3_SO_DIR "${VST3_BUNDLE_DIR}/Contents/x86_64-linux")
set(VST3_RES_DIR "${VST3_BUNDLE_DIR}/Contents/Resources")

add_library(NicheLooper MODULE
    ${PLUGIN_OWN_SOURCES}
    ${VST3_SDK_SOURCES}
)
add_dependencies(NicheLooper generate_drums)

target_include_directories(NicheLooper PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${NATIVE_DIR}"
    "${VST3_SDK_DIR}"
)

target_compile_definitions(NicheLooper PRIVATE
    RELEASE=1
    NDEBUG
)

target_compile_options(NicheLooper PRIVATE
    -fPIC
    -fvisibility=hidden
)

target_link_libraries(NicheLooper PRIVATE
    PkgConfig::CAIRO
    PkgConfig::X11
    pthread
    dl
)

target_link_options(NicheLooper PRIVATE
    -Wl,--no-undefined
)

set_target_properties(NicheLooper PROPERTIES
    PREFIX ""
    SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY "${VST3_SO_DIR}"
)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/moduleinfo.json.in"
    "${VST3_RES_DIR}/moduleinfo.json"
    COPYONLY
)
