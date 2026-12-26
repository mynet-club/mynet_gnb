get_filename_component(GNB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

set(EXTENSION_LIST "${GNB_ROOT}/mynet/extensions.list")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${EXTENSION_LIST}")
file(STRINGS "${EXTENSION_LIST}" MYNET_SRCS)
option(WITH_PROXY "Build MyNet Proxy" ON)
option(WITH_UTC "Build MyNet UTC" ON)
option(WITH_PROBE "Build MyNet Probe" ON)
if(NOT WITH_PROBE)
    list(FILTER MYNET_SRCS EXCLUDE REGEX "^mynet/probe/")
endif()
if(NOT WITH_PROXY)
    list(FILTER MYNET_SRCS EXCLUDE REGEX "^mynet/proxy/")
endif()
if(NOT WITH_UTC)
    list(FILTER MYNET_SRCS EXCLUDE REGEX "^mynet/utc/")
endif()
list(TRANSFORM MYNET_SRCS PREPEND "${GNB_ROOT}/")

set(GNB_ZLIB_SRCS
    ${GNB_ROOT}/libs/zlib/adler32.c
    ${GNB_ROOT}/libs/zlib/deflate.c
    ${GNB_ROOT}/libs/zlib/inffast.c
    ${GNB_ROOT}/libs/zlib/inflate.c
    ${GNB_ROOT}/libs/zlib/inftrees.c
    ${GNB_ROOT}/libs/zlib/trees.c
    ${GNB_ROOT}/libs/zlib/zutil.c
)

set(GNB_CRYPTO_SRCS
    ${GNB_ROOT}/libs/ed25519/add_scalar.c
    ${GNB_ROOT}/libs/ed25519/fe.c
    ${GNB_ROOT}/libs/ed25519/ge.c
    ${GNB_ROOT}/libs/ed25519/key_exchange.c
    ${GNB_ROOT}/libs/ed25519/keypair.c
    ${GNB_ROOT}/libs/ed25519/sc.c
    ${GNB_ROOT}/libs/ed25519/seed.c
    ${GNB_ROOT}/libs/ed25519/sha512.c
    ${GNB_ROOT}/libs/ed25519/sign.c
    ${GNB_ROOT}/libs/ed25519/verify.c
    ${GNB_ROOT}/src/gnb_binary.c
    ${GNB_ROOT}/src/crypto/arc4/arc4.c
    ${GNB_ROOT}/src/crypto/xor/xor.c
    ${GNB_ROOT}/src/crypto/random/gnb_random.c
)

set(GNB_CORE_SRCS
    ${GNB_ROOT}/src/gnb_core.c
    ${GNB_ROOT}/src/gnb_argv.c
    ${GNB_ROOT}/src/gnb_daemon.c
    ${GNB_ROOT}/src/gnb_worker.c
    ${GNB_ROOT}/src/gnb_ctl_block.c
    ${GNB_ROOT}/src/gnb_address.c
    ${GNB_ROOT}/src/gnb_primary_worker.c
    ${GNB_ROOT}/src/gnb_pf_worker.c
    ${GNB_ROOT}/src/gnb_node_worker.c
    ${GNB_ROOT}/src/gnb_index_worker.c
    ${GNB_ROOT}/src/gnb_index_service_worker.c
    ${GNB_ROOT}/src/gnb_secure_index_worker.c
    ${GNB_ROOT}/src/gnb_secure_index_service_worker.c
    ${GNB_ROOT}/src/gnb_detect_worker.c
    ${GNB_ROOT}/src/gnb_conf.c
    ${GNB_ROOT}/src/gnb_conf_file.c
    ${GNB_ROOT}/src/gnb_config_lite.c
    ${GNB_ROOT}/src/gnb_node.c
    ${GNB_ROOT}/src/gnb_udp.c
    ${GNB_ROOT}/src/gnb_payload16.c
    ${GNB_ROOT}/src/gnb_ring_buffer_fixed.c
    ${GNB_ROOT}/src/gnb_time.c
    ${GNB_ROOT}/src/gnb_lru32.c
    ${GNB_ROOT}/src/gnb_fixed_pool.c
    ${GNB_ROOT}/src/gnb_doubly_linked_list.c
    ${GNB_ROOT}/src/gnb_alloc.c
    ${GNB_ROOT}/src/gnb_mmap.c
    ${GNB_ROOT}/src/gnb_realpath.c
    ${GNB_ROOT}/src/gnb_arg_list.c
    ${GNB_ROOT}/src/gnb_log.c
    ${GNB_ROOT}/src/gnb_hash32.c
    ${GNB_ROOT}/src/gnb_keys.c
    ${GNB_ROOT}/src/gnb_nodeid.c
    ${GNB_ROOT}/src/gnb_mod_register.c
    ${GNB_ROOT}/src/unix/unix_platform.c
    ${GNB_ROOT}/libs/hash/murmurhash.c
)

set(GNB_PF_SRCS
    ${GNB_ROOT}/src/gnb_pf.c
    ${GNB_ROOT}/src/gnb_unified_forwarding.c
    ${GNB_ROOT}/src/packet_filter/gnb_pf_route.c
    ${GNB_ROOT}/src/packet_filter/gnb_pf_crypto_xor.c
    ${GNB_ROOT}/src/packet_filter/gnb_pf_crypto_arc4.c
    ${GNB_ROOT}/src/packet_filter/gnb_pf_zip.c
    ${GNB_ROOT}/src/packet_filter/gnb_pf_dump.c
)

add_library(gnb_core OBJECT
    ${GNB_CORE_SRCS}
    ${MYNET_SRCS}
    ${GNB_PF_SRCS}
    ${GNB_CRYPTO_SRCS}
    ${GNB_ZLIB_SRCS}
)

target_include_directories(gnb_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/android
    ${GNB_ROOT}/mynet/integration
    ${GNB_ROOT}/mynet/utc
    ${GNB_ROOT}/mynet/proxy
    ${GNB_ROOT}/src
    ${GNB_ROOT}/libs
    ${GNB_ROOT}/libs/zlib
)

target_compile_definitions(gnb_core PUBLIC
    $<$<NOT:$<BOOL:${WITH_PROBE}>>:GNB_NO_PROBE>
    $<$<NOT:$<BOOL:${WITH_PROXY}>>:GNB_NO_PROXY>
    $<$<NOT:$<BOOL:${WITH_UTC}>>:GNB_NO_UTC>
    GNB_ANDROID_BUILD=1
    NO_GZIP=1
)

target_compile_options(gnb_core PUBLIC
    -O2
    -ffunction-sections
    -fdata-sections
    -Wno-unused-result
    -Wno-format
)

add_subdirectory(platform/android)
