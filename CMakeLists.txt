cmake_minimum_required(VERSION 3.20)
project(camera_guard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# OFFにすると、本体を作らず、テストだけを作る。時間のかかるOpenCVが要らない(GitHubの自動テストで使う)
option(CAMERA_GUARD_BUILD_APP "本体(camera_guard)を作る" ON)

# vcpkg(vcpkg.json)で入るライブラリ
find_package(spdlog CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

# ---- 本体 ----
if(CAMERA_GUARD_BUILD_APP)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(OpenCV CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)

add_executable(camera_guard
    src/main.cpp
    src/common/config.cpp
    src/common/logger.cpp
    src/common/time_util.cpp
    src/common/heartbeat.cpp
    src/storage/event_store.cpp
    src/storage/snapshot_cleaner.cpp
    src/capture/camera_list.cpp
    src/capture/reconnecting_capture.cpp
    src/detector/yolo_dnn_detector.cpp
    src/detector/detection_worker.cpp
    src/detector/motion_analyzer.cpp
    src/detector/motion_detector.cpp
    src/zone/zone.cpp
    src/zone/track_zone.cpp
    src/zone/intrusion_monitor.cpp
    src/tracker/iou_tracker.cpp
    src/notifier/notification_worker.cpp
    src/notifier/discord_notifier.cpp
    src/notifier/snapshot.cpp
)

target_include_directories(camera_guard PRIVATE src)
target_link_libraries(camera_guard PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    ${OpenCV_LIBS}
    CURL::libcurl
    unofficial::sqlite3::sqlite3
)
endif()

# ---- テスト(外部ライブラリなし。第11週で GoogleTest に切り替える予定) ----
enable_testing()
add_executable(zone_tests tests/zone_test.cpp src/zone/zone.cpp)
target_include_directories(zone_tests PRIVATE src)
add_test(NAME zone_tests COMMAND zone_tests)

add_executable(notifier_tests tests/notifier_test.cpp src/notifier/notification_worker.cpp)
target_include_directories(notifier_tests PRIVATE src)
target_link_libraries(notifier_tests PRIVATE spdlog::spdlog)
add_test(NAME notifier_tests COMMAND notifier_tests)

add_executable(event_store_tests tests/event_store_test.cpp src/storage/event_store.cpp src/common/time_util.cpp)
target_include_directories(event_store_tests PRIVATE src)
target_link_libraries(event_store_tests PRIVATE spdlog::spdlog unofficial::sqlite3::sqlite3)
add_test(NAME event_store_tests COMMAND event_store_tests)

add_executable(snapshot_cleaner_tests tests/snapshot_cleaner_test.cpp src/storage/snapshot_cleaner.cpp)
target_include_directories(snapshot_cleaner_tests PRIVATE src)
target_link_libraries(snapshot_cleaner_tests PRIVATE spdlog::spdlog)
add_test(NAME snapshot_cleaner_tests COMMAND snapshot_cleaner_tests)

add_executable(tracker_tests tests/tracker_test.cpp src/tracker/iou_tracker.cpp src/zone/track_zone.cpp src/zone/zone.cpp)
target_include_directories(tracker_tests PRIVATE src)
add_test(NAME tracker_tests COMMAND tracker_tests)

add_executable(monitor_tests tests/monitor_test.cpp src/zone/intrusion_monitor.cpp src/tracker/iou_tracker.cpp src/zone/track_zone.cpp src/zone/zone.cpp)
target_include_directories(monitor_tests PRIVATE src)
add_test(NAME monitor_tests COMMAND monitor_tests)

add_executable(health_tests tests/health_test.cpp)
target_include_directories(health_tests PRIVATE src)
add_test(NAME health_tests COMMAND health_tests)

add_executable(camera_source_tests tests/camera_source_test.cpp)
target_include_directories(camera_source_tests PRIVATE src)
add_test(NAME camera_source_tests COMMAND camera_source_tests)

# 映像取得のテスト。本物のOpenCVの代わりに、偽物(tests/fake_opencv)を使う
add_executable(capture_tests tests/capture_test.cpp src/capture/reconnecting_capture.cpp)
target_include_directories(capture_tests BEFORE PRIVATE tests/fake_opencv src)
target_link_libraries(capture_tests PRIVATE spdlog::spdlog)
add_test(NAME capture_tests COMMAND capture_tests)

add_executable(motion_tests tests/motion_test.cpp src/detector/motion_analyzer.cpp)
target_include_directories(motion_tests PRIVATE src)
add_test(NAME motion_tests COMMAND motion_tests)

add_executable(heartbeat_tests tests/heartbeat_test.cpp src/common/heartbeat.cpp)
target_include_directories(heartbeat_tests PRIVATE src)
target_link_libraries(heartbeat_tests PRIVATE spdlog::spdlog)
add_test(NAME heartbeat_tests COMMAND heartbeat_tests)

set(all_targets zone_tests notifier_tests event_store_tests heartbeat_tests motion_tests tracker_tests monitor_tests health_tests camera_source_tests capture_tests snapshot_cleaner_tests)
if(CAMERA_GUARD_BUILD_APP)
    list(APPEND all_targets camera_guard)
endif()
foreach(target ${all_targets})
    if(MSVC)
        # /utf-8: ソース内の日本語を正しく扱う
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
