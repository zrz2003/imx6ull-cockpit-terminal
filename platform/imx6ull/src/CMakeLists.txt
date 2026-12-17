
aux_source_directory(porting SOURCE)
aux_source_directory(hal SOURCE)
aux_source_directory(utils SOURCE)

add_library(lvgl_porting ${SOURCE})

target_include_directories(lvgl_porting PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/porting
    ${CMAKE_SOURCE_DIR}/component/hal
)

target_include_directories(lvgl_porting PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/hal
    ${CMAKE_CURRENT_LIST_DIR}/porting
    ${CMAKE_CURRENT_LIST_DIR}/utils
    ${CMAKE_SOURCE_DIR}/lvgl
    ${CMAKE_SOURCE_DIR}/component/hal
)

target_compile_definitions(lvgl_porting PRIVATE
    -DLV_LVGL_H_INCLUDE_SIMPLE
    -DLV_CONF_INCLUDE_SIMPLE
)

# Third party libs. Static archives are order sensitive:
# the archive must come AFTER the objects that reference it,
# so they are attached via INTERFACE (CMake appends them at the END
# of the link line, i.e. after liblvgl.a / libfont.a).
target_link_libraries(lvgl_porting INTERFACE
    freetype
    z
    pthread
    rt
    dl
    m
)
