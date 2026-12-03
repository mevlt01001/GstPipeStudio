gps_component(gps_gui_base_icons QT DEPS gps_gui_base_theme Qt6::Widgets)
qt_add_resources(gps_gui_base_icons branding PREFIX "/brand" BASE "${GPS_ROOT}/assets/logo"
    FILES "${GPS_ROOT}/assets/logo/gstpipestudio.svg" "${GPS_ROOT}/assets/logo/animation.gif")
qt_add_resources(gps_gui_base_icons appicon PREFIX "/brand" BASE "${GPS_ROOT}/packaging/icons/hicolor/64x64/apps"
    FILES "${GPS_ROOT}/packaging/icons/hicolor/64x64/apps/gstpipestudio.png")
