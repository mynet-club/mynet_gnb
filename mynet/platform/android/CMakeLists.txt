# Only the platform and upstream headers are visible to this target.
add_library(gnb_android_platform OBJECT
    ${CMAKE_CURRENT_SOURCE_DIR}/gnb_drv_android.c
    ${CMAKE_CURRENT_SOURCE_DIR}/gnb_android_poll.c
    ${CMAKE_CURRENT_SOURCE_DIR}/gnb_android_worker.c
)
target_include_directories(gnb_android_platform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${GNB_ROOT}/src
    ${GNB_ROOT}/libs
)
target_compile_definitions(gnb_android_platform PRIVATE GNB_ANDROID_BUILD=1 NO_GZIP=1)
target_compile_options(gnb_android_platform PRIVATE -O2 -ffunction-sections -fdata-sections)
