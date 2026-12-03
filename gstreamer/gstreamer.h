// gstreamer.h – the face of the gstreamer module: what GStreamer does in this process for the programs. The registry's
// answers (inspector.h, gps-inspect), a launch text read into a Graph (importer.h, gps-import), a Graph checked and
// played once (session.h, gps-run and gps-monitor) or built into a GstBin (builder.h, the gstgpsconf plugin), and the
// execution backend of gps-update (gst_engine.h).
#pragma once

#include "builder.h"
#include "gst_engine.h"
#include "importer.h"
#include "inspector.h"
#include "session.h"
