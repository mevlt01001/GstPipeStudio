# GStreamer: what the studio asks of it. native/ inspects, validates and runs in this process (the command-line tools
# and the gst plugin); check/ asks the helper programs whether this installation's GStreamer can run the studio.
add_subdirectory(native)
add_subdirectory(check)
