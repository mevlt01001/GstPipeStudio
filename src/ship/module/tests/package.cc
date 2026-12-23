// package.cc – packages as ship.package would write them; GPS_TEST_<name>
// chooses one: libgpspkg<name>.so.
// SPDX-License-Identifier: MIT
#include "ship/module/module.h"

#if defined(GPS_TEST_RUN)
GPS_PACKAGED_PIPELINE(
    gpspkgrun,
    R"({"name":"gpspkgrun","version":"0.2.0","description":"A test package",
        "params":[{"name":"frames","element":"v","property":"num-buffers","type":"int64","default":"3"},
                  {"name":"look","element":"v","property":"pattern","type":"string","default":"smpte"}]})",
    R"({"elements":[{"name":"v","factory":"videotestsrc","props":{"num-buffers":"3"}},{"name":"k","factory":"fakesink"}],
        "links":[{"src":"v.src","sink":"k.sink"}],
        "params":[{"name":"frames","element":"v","property":"num-buffers"},{"name":"look","element":"v","property":"pattern"}]})")
#elif defined(GPS_TEST_FILTER)
GPS_PACKAGED_PIPELINE(
    gpspkgfilter,
    R"({"name":"gpspkgfilter","version":"1","description":"Both ends open",
        "params":[{"name":"sleep","element":"id","property":"sleep-time","type":"int64","default":"0"}],
        "ports":[{"name":"id_sink","element":"id","pad":"sink","isSrc":false,"caps":"ANY"},
                 {"name":"id_src","element":"id","pad":"src","isSrc":true,"caps":"video/x-raw"}]})",
    R"({"elements":[{"name":"id","factory":"identity"}],"params":[{"name":"sleep","element":"id","property":"sleep-time"}]})")
#elif defined(GPS_TEST_MISSING)
GPS_PACKAGED_PIPELINE(
    gpspkgmissing,
    R"({"name":"gpspkgmissing","version":"1","description":"Cannot be built"})",
    R"({"elements":[{"name":"x","factory":"no_such_factory"}]})")
#elif defined(GPS_TEST_REFUSED)
GPS_PACKAGED_PIPELINE(
    gpspkgrefused,
    R"({"name":"gpspkgrefused","version":"1","description":"A link GStreamer refuses"})",
    R"({"elements":[{"name":"v","factory":"videotestsrc"},{"name":"a","factory":"audioconvert"},{"name":"k","factory":"fakesink"}],
        "links":[{"src":"v.src","sink":"a.sink"},{"src":"a.src","sink":"k.sink"}]})")
#elif defined(GPS_TEST_FAIL)
GPS_PACKAGED_PIPELINE(
    gpspkgfail,
    R"({"name":"gpspkgfail","version":"1","description":"Fails while it runs"})",
    R"({"elements":[{"name":"v","factory":"videotestsrc"},{"name":"i","factory":"identity","props":{"error-after":"3"}},{"name":"k","factory":"fakesink"}],
        "links":[{"src":"v.src","sink":"i.sink"},{"src":"i.src","sink":"k.sink"}]})")
#elif defined(GPS_TEST_LATE)
// t.src_%u#0 is never asked for, so it never comes; the pipeline still reaches
// EOS.
GPS_PACKAGED_PIPELINE(
    gpspkglate,
    R"({"name":"gpspkglate","version":"1","description":"A pad that never comes"})",
    R"({"elements":[{"name":"v","factory":"videotestsrc","props":{"num-buffers":"2"}},{"name":"f","factory":"funnel"},{"name":"k","factory":"fakesink"},
                    {"name":"w","factory":"videotestsrc","props":{"num-buffers":"2"}},{"name":"t","factory":"tee","props":{"allow-not-linked":"true"}}],
        "links":[{"src":"v.src","sink":"f.sink_%u"},{"src":"f.src","sink":"k.sink"},{"src":"w.src","sink":"t.sink"},{"src":"t.src_%u#0","sink":"f.sink_%u"}]})")
#elif defined(GPS_TEST_NOFILE)
GPS_PACKAGED_PIPELINE(
    gpspkgnofile,
    R"({"name":"gpspkgnofile","version":"1","description":"Cannot start"})",
    R"({"elements":[{"name":"s","factory":"filesrc","props":{"location":"/no/such/file"}},{"name":"k","factory":"fakesink"}],"links":[{"src":"s.src","sink":"k.sink"}]})")
#elif defined(GPS_TEST_BUNDLED)
// gpstestsound is in the plugins folder beside this library only.
GPS_PACKAGED_PIPELINE(
    gpspkgbundled,
    R"({"name":"gpspkgbundled","version":"1","description":"With a plugin of its own",
        "params":[{"name":"care","element":"p","property":"qos","type":"bool","default":"false"}]})",
    R"({"elements":[{"name":"v","factory":"videotestsrc","props":{"num-buffers":"3"}},{"name":"p","factory":"gpstestsound"},{"name":"k","factory":"fakesink"}],
        "links":[{"src":"v.src","sink":"p.sink"},{"src":"p.src","sink":"k.sink"}],"params":[{"name":"care","element":"p","property":"qos"}]})")
#elif defined(GPS_TEST_BROKEN)
GPS_PACKAGED_PIPELINE(gpspkgbroken, "not a manifest", "not a plan")
#endif
