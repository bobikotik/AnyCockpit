cmake_minimum_required(VERSION 3.20)
project(AnyCockpit VERSION 0.17.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/MP /W4 /utf-8 /permissive- /EHsc $<$<CONFIG:Release>:/Z7>)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)

# No VR and no Windows dependencies: everything here is unit-tested.
add_library(anycockpit_core STATIC
    src/core/feel.cpp src/core/hand.cpp src/core/device.cpp src/core/channels.cpp src/core/keys.cpp src/core/steps.cpp src/core/config.cpp src/core/grid.cpp src/core/board.cpp src/core/order.cpp src/core/stack.cpp src/core/language.cpp src/core/gloves.cpp src/core/materials.cpp
    src/controls/factory.cpp src/controls/held_buttons.cpp src/controls/head.cpp src/controls/stick.cpp src/controls/lever.cpp src/controls/mode_lever.cpp src/controls/wheel.cpp src/controls/handlebar.cpp src/controls/yoke.cpp src/controls/shifter.cpp src/controls/handbrake.cpp src/controls/pull.cpp src/controls/mfd.cpp
    src/controls/button.cpp src/controls/switch.cpp src/controls/rotary.cpp src/controls/slider.cpp src/controls/size.cpp src/controls/keyboard.cpp src/controls/grid.cpp src/controls/window.cpp src/controls/trinkets.cpp
    src/interact/cockpit.cpp src/interact/arranging.cpp src/session/pilot.cpp
    src/editor/assign.cpp src/editor/check.cpp src/editor/menu.cpp src/editor/memory.cpp src/editor/library.cpp
    src/editor/changes.cpp src/editor/names.cpp src/editor/unfold.cpp src/core/lettering.cpp src/editor/sheet.cpp src/editor/catalogue.cpp src/editor/drop.cpp src/editor/layout.cpp src/editor/editor.cpp src/editor/edits.cpp src/editor/pages_cockpit.cpp src/editor/pages_control.cpp src/editor/pages_bindings.cpp src/editor/pages_follow.cpp
    src/editor/pages_look.cpp src/editor/pages_profile.cpp src/editor/pages_general.cpp)
target_include_directories(anycockpit_core PUBLIC src)
target_include_directories(anycockpit_core SYSTEM PUBLIC third_party)

add_library(vigem STATIC third_party/vigem/src/ViGEmClient.cpp)
target_include_directories(vigem SYSTEM PUBLIC third_party/vigem/include)
target_compile_options(vigem PRIVATE /w)
target_link_libraries(vigem PUBLIC setupapi)

add_library(anycockpit_platform STATIC
    src/platform/log.cpp src/platform/screens.cpp src/platform/joysticks.cpp
    src/outputs/vjoy.cpp src/outputs/vjoy_output.cpp src/outputs/xbox_output.cpp src/outputs/keyboard_output.cpp
    src/render/renderer.cpp src/render/model.cpp src/render/glove.cpp src/render/wristwatch.cpp src/render/text.cpp src/render/capture.cpp
    src/vr/picture.cpp src/vr/openvr_backend.cpp src/vr/mirror.cpp src/vr/desktop_backend.cpp)
target_include_directories(anycockpit_platform SYSTEM PUBLIC third_party/openvr third_party/cgltf)
target_link_libraries(anycockpit_platform PUBLIC anycockpit_core vigem d3d11 dxgi d3dcompiler windowscodecs dinput8 dxguid ole32 oleaut32 runtimeobject dwmapi
    ${CMAKE_SOURCE_DIR}/third_party/openvr/openvr_api.lib)

add_library(anycockpit_app STATIC src/app/engine.cpp src/app/flight.cpp src/app/cockpit_view.cpp src/app/cockpit_hands.cpp src/app/sound.cpp src/app/crash.cpp src/app/watch.cpp)
target_link_libraries(anycockpit_app PUBLIC anycockpit_platform xaudio2 dbghelp)

add_executable(AnyCockpit WIN32 src/app/main.cpp src/app/window.cpp src/app/editor_tab.cpp src/app/ui.cpp src/app/anycockpit.rc)
target_link_libraries(AnyCockpit PRIVATE anycockpit_app shell32 comdlg32 windowscodecs d2d1 dwrite dwmapi)
add_executable(AnyCockpit-cli src/app/cli.cpp src/app/anycockpit.rc)  # the same without a window: checks and pictures of profiles
target_link_libraries(AnyCockpit-cli PRIVATE anycockpit_app)
string(REPLACE "." "," ANYCOCKPIT_VERSION_NUMBERS ${PROJECT_VERSION})
foreach(program AnyCockpit AnyCockpit-cli)
    target_compile_definitions(${program} PRIVATE ANYCOCKPIT_VERSION="${PROJECT_VERSION}" ANYCOCKPIT_VERSION_NUMBERS=${ANYCOCKPIT_VERSION_NUMBERS})
    target_link_options(${program} PRIVATE /MANIFEST:NO)  # it is in anycockpit.rc
    # Symbols to read crash dumps with; the program names only the file, not the folder it was built in.
    target_link_options(${program} PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:${program}.pdb>)
endforeach()
add_custom_command(TARGET AnyCockpit POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_SOURCE_DIR}/third_party/openvr/openvr_api.dll $<TARGET_FILE_DIR:AnyCockpit>)

add_executable(tests tests/test_feel.cpp tests/test_panel.cpp tests/test_cockpit.cpp tests/test_board.cpp tests/test_order.cpp tests/test_stack.cpp tests/test_car.cpp tests/test_moto.cpp tests/test_yoke.cpp tests/test_handbrake.cpp tests/test_twin.cpp tests/test_pull.cpp tests/test_trinkets.cpp tests/test_mfd.cpp tests/test_check.cpp tests/test_haptics.cpp tests/test_hand.cpp tests/test_follow.cpp tests/test_language.cpp tests/test_editor.cpp tests/test_editor_panels.cpp tests/test_editor_looks.cpp tests/test_editor_profiles.cpp tests/test_editor_bindings.cpp tests/test_pilot.cpp tests/test_sheet.cpp tests/test_drop.cpp tests/test_lettering.cpp)
target_compile_definitions(tests PRIVATE ANYCOCKPIT_ROOT="${CMAKE_SOURCE_DIR}")
target_include_directories(tests SYSTEM PRIVATE third_party/doctest)
target_link_libraries(tests PRIVATE anycockpit_core)
add_custom_command(TARGET tests POST_BUILD COMMAND tests)
