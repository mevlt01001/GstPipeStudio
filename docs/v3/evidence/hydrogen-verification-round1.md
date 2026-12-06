I have dispatched 4 read-only research subagents to verify C1–C40 and Section 8 against the codebase. Waiting for their results.
Waiting for the remaining 3 research subagents (C1–C12, C13–C25, C26–C40).
Waiting for the remaining 2 research subagents (C1–C12, C13–C25).
Waiting for the last research subagent (C1–C12).
Verification of `docs/v3/module-guide.md` (no `V3_MODULE_GUIDE_DRAFT.md` exists; `docs/v3/module-guide.md` is the Turkish v3 draft) against v2 code:

### Section 2 (C1–C40)
C1 | CONFIRMED | gstreamer/terms/gstcompat.h:20,30; pipeline/capstext/capstext.cpp:15-16; gstgpsconf.cpp:22-29 | -
C2 | CONFIRMED | gstreamer/session.cpp:35-39; gstreamer/build/builder.cpp:57-63; studio/export/source/bin/modulebin.cpp:56-65 | -
C3 | CONFIRMED | gstreamer/terms/nativeinfo.cpp:25-67; gui/document/drawer/base/propertyeditor/propertyeditor.cpp:24-100; studio/pluginspec/pluginspec.cpp:45-98; gui/document/drawer/caps/capsfield/capsfieldeditor.cpp:36-60 | -
C4 | CONFIRMED | gstreamer/build/builder.cpp:82-237; studio/export/source/bin/modulebin.cpp:40-210; studio/export/source/plugin/moduleplugin.cpp:152-175 | -
C5 | PARTLY | gstreamer/session.cpp:8-10,116-283; studio/export/source/abi/moduleabi.cpp:75-93; studio/export/source/plugin/moduleplugin.cpp:98-105; common.h:50-58 | `session.cpp` is main owner, but bus/state/stop-timeout logic also lives in `moduleabi.cpp`, `moduleplugin.cpp`, `importer.cpp:96-100`, `common.h`
C6 | CONFIRMED | gstreamer/inspect/inspector.cpp:31-175; studio/pluginspec/pluginspec.cpp:111,147-155; studio/plugins/pluginlibrary.cpp:179; gui/document/drawer/picker/pickerpage.cpp:127-240 | -
C7 | CONFIRMED | gstreamer/import/importer.cpp:32-100 | -
C8 | PARTLY | gstreamer/session.cpp:9,52-53,75-76,99-115; gstreamer/build/builder.cpp:20-23,204-206; studio/documenttiming/documenttiming.h:5-10; studio/agents/tools/pipeline/pipeline_tools.cpp:260-311 | `documenttiming` and MCP tools only hold outer debounce/wait timeouts; temporary ends, settle grace, and live tolerance are only in `session.cpp` and `builder.cpp`
C9 | CONFIRMED | gstreamer/session.cpp:10,188-254; studio/documents/document/run/runsession.cpp:9-43 | -
C10 | CONFIRMED | gstreamer/telemetry/telemetry.cpp:39-163; gstreamer/session.cpp:217-220 | -
C11 | CONFIRMED | studio/helperclient/helperclient.cpp:16-125; gstreamer/gst_engine.cpp:4-18; studio/documents/document/validation/execute/executionbackend.cpp | -
C12 | CONFIRMED | pipeline/wire/wire.cpp:15-60; studio/agents/mcphelpers/mcp_tool_helpers.h:25-118; studio/agents/tools/pipeline/pipeline_tools.cpp:361-379 | -
C13 | CONFIRMED | pipeline/graph/graph.cpp:713-715; pipeline/conf/conf.cpp:89-95,244-296; pipeline/templates/templates.cpp:292-302 | -
C14 | CONFIRMED | studio/projects/projectfile/projectfile.cpp:16-101; pipeline/conf/conf.cpp:245-296 | -
C15 | CONFIRMED | pipeline/templates/templates.h:15-55; pipeline/graph/graph.h:66-74,187-198; gui/document/canvas/base/element/elementitem.cpp:54,115-281 | -
C16 | CONFIRMED | pipeline/graph/graph.cpp:335-363,405-415,451-492,592-675; pipeline/pipeline/pipeline.cpp:100-159 | -
C17 | CONFIRMED | pipeline/pipeline/pipeline.h:89,93; pipeline/pipeline/pipeline.cpp:185-211 | -
C18 | CONFIRMED | studio/savetarget/savetarget.h:15-50; studio/documents/backup/documentbackup.h:17-54; studio/backups/backupservice.h:23-62; studio/documenttiming/documenttiming.h:8 | -
C19 | CONFIRMED | studio/documents/document/validation/validationsession.cpp:7-63; pipeline/pipeline/pipeline.cpp:228-249 | -
C20 | CONFIRMED | studio/pluginspec/pluginspec.cpp:127-246; gui/dialogs/pluginwizard/pluginwizarddialog.cpp:71-330; agent_plugin/gstpipestudio/skills/custom-element-sdk/SKILL.md:17-35 | -
C21 | CONFIRMED | sdk/element/include/gps_elem/archetypes.h:15,67,185,240,349; studio/pluginspec/pluginspec.cpp:131-143; studio/plugins/scaffold/pluginscaffolder.cpp:223-330; gui/dialogs/pluginwizard/pluginwizarddialog.cpp:289-330 | -
C22 | CONFIRMED | studio/plugins/scaffold/pluginscaffolder.cpp:9-11,379-449 | -
C23 | PARTLY | studio/plugins/toolchain/plugintoolchain.cpp:55-80,146-157; studio/export/build/modulebuild.cpp:60-90; studio/export/pipelinecompiler.cpp:106-119; studio/agents/tools/plugins/plugin_tools.cpp:126-139 | MCP (`plugin_tools.cpp`) only forwards `BuildDiagnostic` structs parsed by `DiagnosticParser`; it does not invoke CMake/Ninja or parse compiler errors
C24 | CONFIRMED | studio/export/source/modulesource.cpp:14-16; studio/export/source/abi/moduleabi.cpp:327-354; studio/export/source/plugin/moduleplugin.cpp:11-20,195; studio/export/pipelinecompiler.h:30-42 | -
C25 | CONFIRMED | sdk/runtime/include/gps_runtime/abi.h:10,67-97; studio/export/source/abi/moduleabi.cpp:327-354 | -
C26 | CONFIRMED | processenv.h:24-61,98-124; studio/apppaths/apppaths.cpp:6-35; studio/pluginpaths/pluginpaths.cpp:5-19; studio/helperclient/helperclient.cpp:10-14 | -
C27 | PARTLY | pipeline/files/files.h:13,18; studio/plugins/pluginlibrary.cpp:34,269,444; gui/fileoperations.cpp:180; studio/export/build/modulebuild.cpp:19 | `pipeline/files/files.h` already centralizes POSIX atomic writes for `pipeline/conf`, while `studio/` and `gui/` scatter `QSaveFile`, `moveToTrash`, `QTemporaryDir`
C28 | CONFIRMED | studio/helperclient/helperclient.cpp:16-125; common.h:46-58 | -
C29 | CONFIRMED | sdk/element/CMakeLists.txt:14,29-42,67-75; sdk/element/include/gps_elem/deepstream.h:19-98; gstreamer/inspect/inspector.cpp:56-57; gui/document/drawer/picker/pickerpage.cpp:250 | -
C30 | CONFIRMED | studio/layout/elk/CMakeLists.txt:1-8; studio/layout/elk/elkengine.cpp:9,17 | -
C31 | PARTLY | studio/agents/mcpservercore.cpp:168-221; studio/agents/clients/mcpclientinstaller.cpp:26-31,48-70 | `McpClientInstaller` registers Antigravity, ClaudeDesktop, ClaudeCode, and Codex — not Cursor
C32 | CONFIRMED | gui/commandset.h:18-75; gui/contextmenus.h:18-39; studio/agents/tools/builtin_tools.cpp:22 | -
C33 | CONFIRMED | gui/base/; gui/chrome/; gui/dialogs/; gui/document/; gui/explorer/; gui/mainwindow.h | -
C34 | CONFIRMED | pipeline/graph/graph.h:37-96 | -
C35 | CONFIRMED | pipeline/graph/pads/pads.cpp:10-29; pipeline/graph/graph.cpp:42,69,405; pipeline/names/names.cpp:11; gstreamer/terms/nativepad.cpp:26; gstreamer/import/importer.cpp:262 | -
C36 | CONFIRMED | pipeline/capstext/capstext.cpp:9-154; pipeline/templates/templates.cpp:381,397; gstreamer/terms/nativeinfo.cpp:32-67; gui/document/drawer/caps/capspage.cpp:67,124 | -
C37 | CONFIRMED | pipeline/pipeline/pipeline.cpp:8-13,50; pipeline/conf/conf.cpp:170-233 | -
C38 | CONFIRMED | gstreamer/session.cpp:14-43,140-156,264-279; gstreamer/build/builder.cpp:42-44,74-80 | -
C39 | CONFIRMED | studio/settings/settings.cpp:12-74; processenv.h:63-96 | -
C40 | CONFIRMED | studio/agents/audit/mcpaudit.cpp:15-99 | -

### Section 8
S8.1 | CONFIRMED | studio/export/source/bin/modulebin.cpp:40-238; studio/export/source/plugin/moduleplugin.cpp:157; gstreamer/build/builder.cpp:82-120 | -
S8.2 | CONFIRMED | gui/document/drawer/caps/capsfield/capsfieldeditor.cpp:36-56; gui/document/drawer/base/propertyeditor/propertyeditor.cpp:84-105 | -
S8.3 | PARTLY | gstreamer/inspect/inspector.cpp:54-55; gstreamer/build/element/gst_element_creator.cpp:116; pipeline/nodes/nodes.cpp:68-81; studio/plugins/pluginlibrary.cpp:171-179 | Computed in 4 places (3 full role calculations plus `gst_element_creator.cpp:116` computing `isSource`)
S8.4 | CONFIRMED | gstreamer/inspect/inspector.cpp:56-57; gui/document/drawer/picker/pickerpage.cpp:250 | -
S8.5 | CONFIRMED | studio/agents/tools/catalog/catalog_tools.cpp:88-97,139-178; studio/agents/tools/pipeline/pipeline_tools.cpp:362-379; pipeline/wire/wire.cpp:26-55 | -
S8.6 | CONFIRMED | gstreamer/session.cpp:8-10,75-76; studio/agents/mcpservercore.cpp:187,191; studio/documenttiming/documenttiming.h:7-8; studio/export/build/modulebuild.cpp:89; gui/saveflow.h:32 | -
S8.7 | CONFIRMED | studio/plugins/CMakeLists.txt:6; studio/plugins/scaffold/CMakeLists.txt:1; studio/plugins/toolchain/CMakeLists.txt:1; studio/export/CMakeLists.txt:7 | -
S8.8 | CONFIRMED | pipeline/graph/graph.cpp:713-715; pipeline/conf/conf.cpp:89-95 | -
S8.9 | PARTLY | scripts/check_architecture.py:76-81,322-335; studio/pluginspec/; studio/documenttiming/; studio/savetarget/ | `is_ancestor` forbids child-to-ancestor-with-code use, not external use of children; flattening to `studio/` root also reflects parent folders holding code and lifting shared vocabulary/contract modules
S8.10 | CONFIRMED | docs/PRODUCT_VISION.md:7,27,30,32,35,41,46,51,53 | -

### Missing v2 places (up to 10)
1. `pipeline/launchtext/launchtext.cpp:13-100` (C7: `gst-launch` continuation/prefix/bang normalization)
2. `pipeline/capstext/capstext.cpp:26-48` (C3: GType names `gchararray`, `gint`, `GstFraction`, `GstBitmask` mapping)
3. `gstgpsconf.cpp:68-88` & `studio/export/source/plugin/moduleplugin.cpp:48-67` (C3: `G_TYPE_FUNDAMENTAL` `cloneSpec`/`cloneParamSpec`)
4. `gstreamer/terms/nativeinfo.cpp:171-193` (C6: `structuresOf` extracts `GstCapsFeatures` such as `memory:NVMM`)
5. `pipeline/nodes/nodes.cpp:68-81` (C6, C16: `NodeShape::role` and `NodeShape::firstFree`)
6. `studio/templates/templatelibrary.h:33-100` & `studio/documents/document/templatecopies/templateinstances.h:27-60` (C15: template revision tracking, expanded state, parameter choices)
7. `pipeline/graph/graph.cpp:250-285` & `studio/export/pipelinecompiler.cpp:49-58` (C37: `trackedSubplan` reachable subgraph & export template flattening)
8. `studio/environment/environmentservice.cpp:13-18,40` & `studio/environment/startup/startupcheck.cpp:20,51-52` (C29: `/proc/driver/nvidia/version` and NVIDIA element count check)
9. `sdk/runtime/src/pipeline.cpp:81-95` (C25: runtime loader checks `GPS_PIPELINE_ABI_VERSION` and `GPS_PIPELINE_MODULE_SYMBOL`)
10. `studio/canvasmetrics/canvasmetrics.h:5-25` & `studio/viewpreferences/viewpreferences.h:12-32` (C33: canvas box/pad geometry and routing preferences)
