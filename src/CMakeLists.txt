# The program's modules: leaves only, inner folders group them. A module comes after the ones it uses.
set(GPS_BIN ${CMAKE_BINARY_DIR}/bin)
set(GPS_FIXTURES ${GPS_SRC_ROOT}/testing/make_fixtures.sh)   # makes the media files some tests play

add_library(gps_testing INTERFACE)
target_include_directories(gps_testing INTERFACE ${GPS_SRC_ROOT})
gps_map_uses(testing_libs PkgConfig::GST)                     # testing/ also holds the tests' GStreamer plugins
gps_map_block(testing "${GPS_SRC_ROOT}/testing/check.h" "${testing_libs}")
add_subdirectory(testing)

foreach(module
        commands layoutengine geometry routing sight json calls cppliteral identifier search
        os/cli os/clock os/files os/process os/places os/machine os/toolchain
        nvidia/badge
        forge/spec forge/parts forge/codegen forge/script forge/blocks forge/way forge/store
        model/padkey model/caps model/capswords model/mismatch model/catalog model/kind model/everyday model/factoryfilter model/stock
        model/plan model/graph model/meter model/history
        gst/base gst/value gst/unseen gst/mismatch gst/pipeline gst/parse gst/registry gst/pretend
        engine/api engine/policy engine/metrics engine/verdict engine/local engine/supervisor
        doc/conffile doc/launchtext doc/importing doc/templates doc/projectfile doc/planning doc/editrules doc/editops
        doc/session doc/validationschedule doc/library doc/environment doc/support doc/trend doc/backups doc/versions
        doc/pace doc/timeline doc/hotexit doc/diagram doc/arrangement doc/lookup doc/view doc/problems doc/standing doc/panechoice
        wire
        ai/bridge ai/transport ai/audit ai/clients
        ship/manifest ship/module ship/package
        forge/workshop forge/draft forge/trial
        ai/tools
        programs/gps-run programs/gps-check programs/gps-inspect programs/gps-monitor programs/gps-import
        programs/gps-element programs/gps-ship programs/gps-mcp programs/gps-edit programs/gps-doctor programs/gps-project
        programs/gps-engine-worker programs/gstgpsconf)
    add_subdirectory(${module})
endforeach()

if(Qt6_FOUND)
    foreach(module
            qtui ui/look ui/dock
            ui/codeview ui/blocksview ui/definitionform ui/trialview ui/chart ui/panes ui/elementstudio
            ui/boxart ui/linkart ui/drawing ui/canvas ui/zoombar ui/findbar ui/beginpage ui/inspector ui/stage ui/elementlist
            ui/topbar ui/sidebar ui/history ui/explorer ui/palette ui/menus ui/tabs ui/editflow ui/fileflow ui/disknotice ui/runflow ui/exportflow
            ui/elementflow ui/document ui/finder ui/aiguest ui/settings ui/window
            programs/gstpipestudio)
        add_subdirectory(${module})
    endforeach()
endif()
