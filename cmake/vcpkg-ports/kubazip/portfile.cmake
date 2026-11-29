# Overlay of vcpkg's kubazip port at this repository's baseline (f87344cac0), changed in REF and SHA512 only;
# every other file in this directory is the baseline's port, unchanged.
#
# Upstream re-pointed its v0.3.14 tag after the baseline was pinned: GitHub's archive of the tag now holds commit
# 9aa49a35 and no longer matches the baseline's SHA512, so a configure with neither a cached download nor a cached
# binary of this port fails here. This builds 0230fd90, the commit the tag named when the baseline was pinned: its
# archive extracts to the same 44 files as the tag archive the baseline's SHA512 describes, the source every earlier
# configure built.
# Delete this overlay only when the baseline moves to vcpkg 504152f3f (2026-11-21) or later. The v0.3.15 tag moved
# too, so every earlier vcpkg commit names a stale hash for kubazip: 0.3.14's, then from abb6dda5cc (2026-08-30)
# 0.3.15's, until 504152f3f corrected it.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO kuba--/zip
    REF 0230fd900b9f18c770b02c887d0395aebf1d8ea5
    SHA512 b5eaf1747cf28dfaa17c908d1745bcfbf365179f2878ee8ddd33ad1a818f955dc72052e964435d8b8a7aeff16475c76ee0d51981a8f047feb404481476fe80c5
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
