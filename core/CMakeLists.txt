cmake_minimum_required(VERSION 3.21)
project(ZadkielCoreTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
enable_testing()
add_executable(zadkiel-core-test ../tests/core.cpp)
add_test(NAME core COMMAND zadkiel-core-test)

add_executable(zadkiel-live-test ../tests/live.cpp)
add_test(NAME live COMMAND zadkiel-live-test)

add_executable(zadkiel-prediction-test ../tests/prediction.cpp)
add_test(NAME prediction COMMAND zadkiel-prediction-test)

add_executable(zadkiel-trajectory-test ../tests/trajectory.cpp)
add_test(NAME trajectory COMMAND zadkiel-trajectory-test)

add_executable(zadkiel-restore-test ../tests/restore_transaction.cpp)
add_test(NAME restore COMMAND zadkiel-restore-test)

add_executable(zadkiel-feedback-test ../tests/correction_feedback.cpp)
add_test(NAME feedback COMMAND zadkiel-feedback-test)

add_executable(zadkiel-presets-test ../tests/presets.cpp)
add_test(NAME presets COMMAND zadkiel-presets-test)

add_executable(zadkiel-layout-test ../tests/panel_layout.cpp)
add_test(NAME panel-layout COMMAND zadkiel-layout-test)
