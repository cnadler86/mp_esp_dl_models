include(${MICROPY_DIR}/py/py.cmake)

add_library(usermod_mp_esp_dl INTERFACE)
add_dependencies(usermod_mp_esp_dl esp-dl)

# Set C++20 standard for ESP-DL (required for concepts/requires clauses)
target_compile_features(usermod_mp_esp_dl INTERFACE cxx_std_20)

target_include_directories(usermod_mp_esp_dl INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}
)

target_sources(usermod_mp_esp_dl INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/mp_esp_dl_module.c
    ${CMAKE_CURRENT_LIST_DIR}/lib/mpfile.c
    ${CMAKE_CURRENT_LIST_DIR}/lib/esp_dl_mpfile_wrapper.c
)

if (MP_DL_FACE_DETECTOR_ENABLED)
    message(STATUS "Adding face detector model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_FACE_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl human_face_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_face_detector.cpp
    )
endif()

if (MP_DL_IMAGENET_CLS_ENABLED)
    message(STATUS "Adding imagenet_cls model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_IMAGENET_CLS_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl imagenet_cls)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_imagenet_cls.cpp
    )
endif()

if (MP_DL_PEDESTRIAN_DETECTOR_ENABLED)
    message(STATUS "Adding pedestrian_detect model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_PEDESTRIAN_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl pedestrian_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_human_detector.cpp
    )
endif()

if (MP_DL_FACE_RECOGNITION_ENABLED)
    message(STATUS "Adding face_recognition model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_FACE_RECOGNITION_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl human_face_recognition)
    target_compile_options(usermod_mp_esp_dl INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-frtti>)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_face_recognition.cpp
    )
endif()

if (MP_DL_COCO_DETECTOR_ENABLED)
    message(STATUS "Adding coco_detect model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_COCO_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl coco_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_coco_detector.cpp
    )
endif()

if (MP_DL_CAT_DETECTOR_ENABLED)
    message(STATUS "Adding cat_detect model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_CAT_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl cat_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_cat_detector.cpp
    )
endif()

if (MP_DL_DOG_DETECTOR_ENABLED)
    message(STATUS "Adding dog_detect model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_DOG_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl dog_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_dog_detector.cpp
    )
endif()

if (MP_DL_HAND_DETECTOR_ENABLED)
    message(STATUS "Adding hand_detect model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_HAND_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl hand_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_hand_detector.cpp
    )
endif()

if (MP_DL_HAND_GESTURE_ENABLED)
    message(STATUS "Adding hand_gesture_recognition model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_HAND_GESTURE_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl hand_detect hand_gesture_recognition)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_hand_gesture_recognizer.cpp
    )
endif()

if (MP_DL_POSE_DETECTOR_ENABLED)
    message(STATUS "Adding coco_pose model binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_POSE_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl coco_pose)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_pose_detector.cpp
    )
endif()

if (MP_DL_MOTION_DETECTOR_ENABLED)
    message(STATUS "Adding motion_detect binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_MOTION_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl motion_detect)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_motion_detector.cpp
    )
endif()

if (MP_DL_COLOR_DETECTOR_ENABLED)
    message(STATUS "Adding color_detect binding (opencv-mobile)")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_COLOR_DETECTOR_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl color_detect)

    if(EXISTS "${CMAKE_SOURCE_DIR}/managed_components/100312dog__opencv-mobile-prebuilt-newlib/include/opencv4")
        target_include_directories(usermod_mp_esp_dl INTERFACE
            ${CMAKE_SOURCE_DIR}/managed_components/100312dog__opencv-mobile-prebuilt-newlib/include/opencv4
        )
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/managed_components/100312dog__opencv-mobile-prebuilt-picolibc/include/opencv4")
        target_include_directories(usermod_mp_esp_dl INTERFACE
            ${CMAKE_SOURCE_DIR}/managed_components/100312dog__opencv-mobile-prebuilt-picolibc/include/opencv4
        )
    endif()

    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_color_detector.cpp
    )
endif()

if (MP_DL_QR_READER_ENABLED)
    message(STATUS "Adding QR reader binding")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MP_DL_QR_READER_ENABLED=1)
    add_dependencies(usermod_mp_esp_dl quirc)
    target_sources(usermod_mp_esp_dl INTERFACE
        ${CMAKE_CURRENT_LIST_DIR}/esp_qr_reader.cpp
    )
    message(STATUS "Increasing MICROPY_TASK_STACK_SIZE to 32KB for QR reader support")
    target_compile_definitions(usermod_mp_esp_dl INTERFACE MICROPY_TASK_STACK_SIZE=32768)
endif()

# Ensure mp_jpeg finds espressif__esp_new_jpeg in out-of-tree boards/ builds
if(NOT DEFINED ESP_JPEG_DIR AND EXISTS "${CMAKE_SOURCE_DIR}/managed_components/espressif__esp_new_jpeg")
    set(ESP_JPEG_DIR "${CMAKE_SOURCE_DIR}/managed_components/espressif__esp_new_jpeg")
endif()

# Check if Camera is set or if Camera directory exists two levels up
if(DEFINED MP_CAMERA_DIR AND EXISTS "${MP_CAMERA_DIR}")
    message(STATUS "Using user-defined MP_CAMERA_DIR: ${MP_CAMERA_DIR}")
    if(EXISTS "${MP_CAMERA_DIR}/micropython.cmake")
        set(MP_CAMERA_SRC "${MP_CAMERA_DIR}/micropython.cmake")
    else()
        set(MP_CAMERA_SRC "${MP_CAMERA_DIR}/src/micropython.cmake")
    endif()
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../micropython-camera-API")
    message(STATUS "Found micropython-camera-API directory at same level as mp_esp_dl module")
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../micropython-camera-API/micropython.cmake")
        set(MP_CAMERA_SRC "${CMAKE_CURRENT_LIST_DIR}/../../micropython-camera-API/micropython.cmake")
    else()
        set(MP_CAMERA_SRC "${CMAKE_CURRENT_LIST_DIR}/../../micropython-camera-API/src/micropython.cmake")
    endif()
endif()

# Add MP_CAMERA_SRC cmake file to target_sources if it is defined
if(DEFINED MP_CAMERA_SRC AND EXISTS "${MP_CAMERA_SRC}")
    include(${MP_CAMERA_SRC})
else()
    message(WARNING "MP_CAMERA_SRC not found or not defined!")
    if(DEFINED MP_JPEG_DIR AND EXISTS "${MP_JPEG_DIR}")
        message(STATUS "Using user-defined MP_JPEG_DIR: ${MP_JPEG_DIR}")
        if(EXISTS "${MP_JPEG_DIR}/micropython.cmake")
            set(MP_JPEG_SRC "${MP_JPEG_DIR}/micropython.cmake")
        else()
            set(MP_JPEG_SRC "${MP_JPEG_DIR}/src/micropython.cmake")
        endif()
    elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../mp_jpeg")
        message(STATUS "Found mp_jpeg directory at same level as mp_esp_dl module")
        if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../mp_jpeg/micropython.cmake")
            set(MP_JPEG_SRC "${CMAKE_CURRENT_LIST_DIR}/../../mp_jpeg/micropython.cmake")
        else()
            set(MP_JPEG_SRC "${CMAKE_CURRENT_LIST_DIR}/../../mp_jpeg/src/micropython.cmake")
        endif()
    endif()

    if(DEFINED MP_JPEG_SRC AND EXISTS "${MP_JPEG_SRC}")
        include(${MP_JPEG_SRC})
    else()
        message(WARNING "MP_JPEG_SRC not found or not defined!")
    endif()
endif()

# Deactivate ROM text compression for module
target_compile_definitions(usermod_mp_esp_dl INTERFACE
    MICROPY_ROM_TEXT_COMPRESSION=0
)

target_link_libraries(usermod INTERFACE usermod_mp_esp_dl)

micropy_gather_target_properties(usermod_mp_esp_dl)
