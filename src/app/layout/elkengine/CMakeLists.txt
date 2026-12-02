gps_component(gps_app_layout_elkengine QT DEPS gps_app_layout_layoutgraph Qt6::Gui Qt6::Network)
target_link_libraries(gps_app_layout_elkengine PRIVATE gps_quickjs)
# elkjs 0.10.0 (EPL-2.0), unchanged: the ELK layout the layout::ElkEngine runs in QuickJS.
qt_add_resources(gps_app_layout_elkengine elk PREFIX "/layout" BASE "${GPS_ROOT}/external/elkjs"
    FILES "${GPS_ROOT}/external/elkjs/elk.bundled.js")
