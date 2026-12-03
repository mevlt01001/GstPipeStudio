# What a document shows under its canvas and in the status bar: the log, the last validation, live metrics and the
# validating indicator.
add_subdirectory(log)
add_subdirectory(validation)
add_subdirectory(metrics)
add_subdirectory(statusbar)

gps_node(gps_gui_document_panes gps_gui_document_panes_log gps_gui_document_panes_validation gps_gui_document_panes_metrics gps_gui_document_panes_statusbar)
