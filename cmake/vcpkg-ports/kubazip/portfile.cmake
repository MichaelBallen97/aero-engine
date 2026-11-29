# Overlay of vcpkg's kubazip port at this repository's baseline (f87344cac0), changed in REF and SHA512 only;
# every other file in this directory is the baseline's port, unchanged.
#
# Upstream rewrote kuba--/zip's history after the baseline was pinned and re-pointed its v0.3.14 tag from commit
# 0230fd90 to the rewritten 9aa49a35, so GitHub's archive of the tag no longer matches the baseline's SHA512, and a
# configure with neither a cached download nor a cached binary of this port fails here. This builds 9aa49a35 by its
# commit id: its tree is byte-identical to 0230fd90's (44 files), the source every earlier configure built, and
# unlike 0230fd90 it is reachable from upstream's master.
# Delete this overlay only when the baseline moves to vcpkg 504152f3f (2026-11-21) or later. The v0.3.15 tag moved
# too, so every earlier vcpkg commit names a stale hash for kubazip: 0.3.14's, then from abb6dda5cc (2026-08-30)
# 0.3.15's, until 504152f3f corrected it.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO kuba--/zip
    REF 9aa49a3504cc2600a4bf4a7de1acd67dac819792
    SHA512 c4625b77f9eee4b8c945b98d87076dce6fc61630981ef2980ef5ebbc66fee253ee5ea4bca97ad1bf217506dfb47a7883fa67a0b214843f902a3ddcaca538773d
    HEAD_REF master
    PATCHES
        fix-name-conflict.diff
        disable-werror.patch
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DCMAKE_DISABLE_TESTING=ON
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/zip" PACKAGE_NAME "zip-kuba--")

if(VCPKG_LIBRARY_LINKAGE STREQUAL "dynamic")
    vcpkg_replace_string("${CURRENT_PACKAGES_DIR}/include/kubazip/zip/zip.h" "#ifndef ZIP_SHARED" "#if 0")
endif()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")

# legacy polyfill
file(INSTALL "${CURRENT_PORT_DIR}/kubazipConfig.cmake" "${CURRENT_PORT_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.txt")
