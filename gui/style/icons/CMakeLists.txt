gps_component(gps_gui_style_icons QT DEPS gps_gui_style_theme Qt6::Widgets)
qt_add_resources(gps_gui_style_icons branding PREFIX "/brand" BASE "${GPS_ROOT}/apps/studio/assets/logo"
    FILES "${GPS_ROOT}/apps/studio/assets/logo/gstpipestudio.svg" "${GPS_ROOT}/apps/studio/assets/logo/animation.gif")
qt_add_resources(gps_gui_style_icons appicon PREFIX "/brand" BASE "${GPS_ROOT}/apps/studio/packaging/icons/hicolor/64x64/apps"
    FILES "${GPS_ROOT}/apps/studio/packaging/icons/hicolor/64x64/apps/gstpipestudio.png")
