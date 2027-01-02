file(GLOB_RECURSE cSrc CONFIGURE_DEPENDS "*.cpp")
# exclude scripts/ and any stray build/ dirs inside the source tree
list(FILTER cSrc EXCLUDE REGEX ".*/scripts/.*")
list(FILTER cSrc EXCLUDE REGEX ".*/build/.*")
list(FILTER cSrc EXCLUDE REGEX ".*/tests/.*")
add_executable(c-game ${cSrc})

add_executable(azgaar-map-tests
    tests/AzgaarMapTests.cpp
    game/azgaar/AzgaarMapDocument.cpp
    game/azgaar/AzgaarPack.cpp
    game/azgaar/AzgaarWorld.cpp
    game/azgaar/AzgaarJourney.cpp
    game/azgaar/AzgaarIce.cpp
    game/azgaar/AzgaarRoadCorridor.cpp
    game/azgaar/Delaunator.cpp)
target_include_directories(azgaar-map-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/game
    ${CMAKE_SOURCE_DIR}/c-utils
    ${thirdparty}
    ${thirdparty}/libzip/git/${platform_dir}/
    ${thirdparty}/ktx/git/include/
    ${thirdparty}/sdl/git/include/
    ${thirdparty}/jansson/git/${platform_dir}/include
    ${thirdparty}/jansson/git/src)
target_precompile_headers(azgaar-map-tests PRIVATE ${CMAKE_SOURCE_DIR}/c-utils/Utils.h)
target_link_libraries(azgaar-map-tests PRIVATE
    ${thirdparty}/jansson/git/${platform_dir}/lib/libjansson.a)
target_compile_definitions(azgaar-map-tests PRIVATE
    AZGAAR_TEST_MAP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/pak_1/azgaar")

# libktx.a bundles its own zstd beside the Basis encoder, which collides with
# the project's libzstd.a (same ZSTD_* symbols, older bundled version).  Strip
# that object from a private copy; KTX only calls standard ZSTD_* entry points,
# all of which libzstd.a provides.
set(KTX_LIB "${thirdparty}/ktx/git/${platform_dir}/libktx.a")
set(KTX_LIB_NOZSTD "${CMAKE_BINARY_DIR}/thirdparty/libktx_nozstd.a")
set(KTX_LINK_LIB "${KTX_LIB}")
if (WIN32)
    set(KTX_ZSTD_MEMBER "zstd.c.obj")
else ()
    set(KTX_ZSTD_MEMBER "zstd.c.o")
endif ()
execute_process(
    COMMAND "${CMAKE_AR}" t "${KTX_LIB}"
    OUTPUT_VARIABLE KTX_AR_MEMBERS
    RESULT_VARIABLE KTX_AR_RESULT
    ERROR_QUIET)
string(FIND "${KTX_AR_MEMBERS}" "${KTX_ZSTD_MEMBER}" KTX_ZSTD_POS)
if (KTX_AR_RESULT EQUAL 0 AND KTX_ZSTD_POS GREATER -1)
    add_custom_command(
        OUTPUT "${KTX_LIB_NOZSTD}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/thirdparty"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${KTX_LIB}" "${KTX_LIB_NOZSTD}"
        COMMAND ${CMAKE_AR} d "${KTX_LIB_NOZSTD}" "${KTX_ZSTD_MEMBER}"
        DEPENDS "${KTX_LIB}"
        COMMENT "Preparing libktx.a without its bundled zstd object"
        VERBATIM)
    add_custom_target(ktx_nozstd DEPENDS "${KTX_LIB_NOZSTD}")
    add_dependencies(c-game ktx_nozstd)
    set(KTX_LINK_LIB "${KTX_LIB_NOZSTD}")
endif ()

target_include_directories(c-game PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/game)

# Linking c-engine transitively gives us:
#   - c-engine include dir (c-engine/)
#   - c-utils include dir and thirdparty dirs (via c-utils PUBLIC)
#   - both precompiled headers (Utils.h, pch.h)
target_link_libraries(c-game PRIVATE
    -Wl,--start-group
    c-engine
    c-utils

    # zip
    ${thirdparty}/libzip/git/${platform_dir}/lib/libzip.a
    ${thirdparty}/bzip2/git/${platform_dir}/libbz2_static.a
    ${thirdparty}/zlib/git/${platform_dir}/libzs.a
    ${thirdparty}/zstd/git/${platform_dir}/lib/libzstd.a

    # render
    ${thirdparty}/sdl/git/${platform_dir}/libSDL3.a
    ${thirdparty}/stb/git/${platform_dir}/libstb.a
    ${thirdparty}/volk/git/${platform_dir}/libvolk.a
    ${thirdparty}/vma/git/${platform_dir}/libvma.a
    ${thirdparty}/cgltf/git/${platform_dir}/libcgltf.a
    ${KTX_LINK_LIB}
    ${thirdparty}/rmlui/wrapper/${platform_dir}/libcrmlui.a
    ${thirdparty}/rmlui/git/${platform_dir}/librmlui_lua.a
    ${thirdparty}/rmlui/git/${platform_dir}/librmlui_debugger.a
    ${thirdparty}/rmlui/git/${platform_dir}/librmlui.a
    ${thirdparty}/meshoptimizer/git/${platform_dir}/libmeshoptimizer.a
    ${thirdparty}/fsr3.1/git/sdk/${platform_dir}/libffx_fsr3upscaler_vk.a

    # audio
    ${thirdparty}/soloud/git/${platform_dir}/libsoloud.a

    # physics
    ${thirdparty}/jolt/wrapper/${platform_dir}/libcjolt.a
    ${thirdparty}/jolt/git/${platform_dir}/libJolt.a

    # navigation
    ${thirdparty}/recast/wrapper/${platform_dir}/libcrecast.a
    ${thirdparty}/recast/git/${platform_dir}/Recast/libRecast.a
    ${thirdparty}/recast/git/${platform_dir}/Detour/libDetour.a

    # tools
    ${thirdparty}/lua/git/${platform_dir}/liblua.a
    ${thirdparty}/jansson/git/${platform_dir}/lib/libjansson.a
    ${thirdparty}/thpool/${platform_dir}/libthpool.a
    ${thirdparty}/sqlite/git/${platform_dir}/libsqlite3.a
    ${thirdparty}/freetype/git/${platform_dir}/libfreetype.a
    ${thirdparty}/harfbuzz/git/${platform_dir}/libharfbuzz.a
    ${thirdparty}/png/git/${platform_dir}/libpng.a
    ${thirdparty}/brotli/git/${platform_dir}/libbrotlidec.a
    ${thirdparty}/brotli/git/${platform_dir}/libbrotlicommon.a
    ${thirdparty}/openexr/git/${platform_dir}/src/lib/OpenEXRCore/libOpenEXRCore-4_0.a
    ${thirdparty}/openexr/git/${platform_dir}/external/OpenJPH/src/core/libopenjph.a
    -Wl,--end-group
)

target_include_directories(c-game PUBLIC ${thirdparty}/rmlui/git/Include)
target_include_directories(c-game PUBLIC ${thirdparty}/fsr3.1/git/sdk/include)
target_include_directories(c-game PUBLIC ${thirdparty}/recast/wrapper/src)

if (WIN32)
    target_link_libraries(c-game PRIVATE bcrypt hid)
    target_link_libraries(c-game PRIVATE imm32 setupapi version winmm) # sdl
    target_link_libraries(c-game PRIVATE stdc++)
    target_link_libraries(c-game PRIVATE -static pthread)
    target_include_directories(c-game PUBLIC /home/enes/Sdks/VulkanSDK-win/1.4.313.0/Include/)
elseif (LINUX)
    target_link_libraries(c-game PRIVATE stdc++ pthread dl m bsd)
    target_include_directories(c-game PUBLIC /home/enes/Sdks/VulkanSDK-linux/1.4.313.0/x86_64/include/)
endif ()
