if(NOT TARGET gps_quickjs)
    add_subdirectory(${GPS_ROOT}/external/quickjs ${CMAKE_BINARY_DIR}/external/quickjs)
endif()
gps_component(gps_vocabulary_canvas_layout_elk QT DEPS gps_vocabulary_canvas_layout_graph Qt6::Gui)
target_link_libraries(gps_vocabulary_canvas_layout_elk PRIVATE gps_quickjs)
# elkjs 0.10.0 (EPL-2.0), unchanged: the ELK layout the layout::ElkEngine runs in QuickJS.
qt_add_resources(gps_vocabulary_canvas_layout_elk elk PREFIX "/layout" BASE "${GPS_ROOT}/external/elkjs"
    FILES "${GPS_ROOT}/external/elkjs/elk.bundled.js")
