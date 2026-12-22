// script_test.cc – the language: what it writes, and what it says is wrong.
// SPDX-License-Identifier: MIT

#include "forge/script/script.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "forge/script/tree.h"
#include "forge/spec/spec.h"
#include "testing/check.h"

namespace {

using gps::forge::Caps;
using gps::forge::CompiledScript;
using gps::forge::CompileScript;
using gps::forge::Direction;
using gps::forge::Port;
using gps::forge::Property;
using gps::forge::PropertyType;
using gps::forge::Spec;

Spec Filter(const std::string& formats = "RGBA") {
  Spec s;
  s.id = "brighten";
  s.long_name = "Brighten";
  Port in, out;
  in.name = "sink";
  out.name = "src";
  out.direction = Direction::kSrc;
  in.caps_detail = out.caps_detail = formats;
  s.ports = {in, out};
  Property amount;
  amount.name = "amount";
  amount.type = PropertyType::kInt;
  amount.default_value = "20";
  s.properties = {amount};
  return s;
}

Spec Transform() {
  Spec s = Filter();
  s.ports[0].caps = s.ports[1].caps = Caps::kAny;
  return s;
}

Spec Audio(const std::string& formats = "S16LE,F32LE") {
  Spec s = Filter(formats);
  s.ports[0].caps = s.ports[1].caps = Caps::kAudioRaw;
  return s;
}

Spec Sink() {
  Spec s = Filter();
  s.ports.pop_back();
  return s;
}

Spec Source() {
  Spec s = Filter();
  s.ports.erase(s.ports.begin());
  return s;
}

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

// The first problem's words, "line:column severity message (fix)".
std::string First(const CompiledScript& c) {
  if (c.problems.empty()) return "";
  const auto& p = c.problems.front();
  return std::to_string(p.line) + ":" + std::to_string(p.column) + " " +
         p.severity + " " + p.message +
         (p.fix.empty() ? "" : " (" + p.fix + ")");
}

}  // namespace

int main() {
  std::puts("-- a video filter: the pixels, a property, the end");
  {
    const CompiledScript c =
        CompileScript(Filter(),
                      "on frame(f):\n"
                      "    for p in f.pixels():\n"
                      "        p.r = clamp(p.r + amount, 0, 255)\n"
                      "        p.g += amount\n");
    GPS_CHECK_EQ(First(c), "");
    GPS_CHECK(c.Ok());
    for (const char* part :
         {"[[maybe_unused]] VideoFrame& f = frame;",
          "[[maybe_unused]] const int64_t amount = "
          "static_cast<int64_t>(prop_amount_);",
          "int gps_r = -1, gps_g = -1;",
          "case GST_VIDEO_FORMAT_RGBA: gps_r = 0; gps_g = 1; break;",
          "for (int gps_y = 0; gps_y < frame.height(); ++gps_y) {",
          "[[maybe_unused]] uint8_t* p = gps_row + gps_x * "
          "frame.pixelStride(0);",
          "p[gps_r] = gps_sat(std::clamp<int64_t>((int64_t{p[gps_r]} + "
          "amount), 0, 255));",
          "p[gps_g] = gps_sat(int64_t{p[gps_g]} + (amount));",
          "        return GST_FLOW_OK;\n"}) {
      GPS_CHECK(Contains(c.cpp, part));
    }
    GPS_CHECK(!Contains(c.cpp, "gps_known"));  // RGBA: every frame is read
    GPS_CHECK((c.includes == std::vector<std::string>{"<algorithm>"}));
  }
  {  // a format pixels() cannot read: those frames go on unchanged
    const CompiledScript c = CompileScript(
        Filter("RGBA,NV12"),
        "on frame(f):\n    for p in f.pixels():\n        p.b = 0\n");
    GPS_CHECK(c.Ok() && Contains(c.cpp, "if (gps_known) {") &&
              Contains(c.cpp, "default: gps_known = false; {") &&
              Contains(c.cpp, "it does not read %s, so nothing is changed"));
    GPS_CHECK_EQ(First(c),
                 "2:5 warning pixels() does not read NV12: frames in it go on "
                 "unchanged");
    GPS_CHECK_EQ(c.problems.size(), size_t{1});
  }
  {  // GRAY8 has no r: a warning, and the write is guarded
    const CompiledScript c = CompileScript(
        Filter("RGBA,GRAY8"),
        "on frame(f):\n    for p in f.pixels():\n        p.r = 255 - p.r\n");
    GPS_CHECK(c.Ok() && Contains(c.cpp, "if (gps_r >= 0) p[gps_r]"));
    GPS_CHECK_EQ(First(c),
                 "3:9 warning GRAY8 has no `r`: there it reads 0, and giving "
                 "it a value does nothing");
  }

  std::puts("-- a transform: drop, a time, if and range");
  {
    const CompiledScript c =
        CompileScript(Transform(),
                      "on buffer(b):\n"
                      "    if b.size < 10:\n"
                      "        drop\n"
                      "    total = 0\n"
                      "    for i in range(3):\n"
                      "        total += i\n"
                      "    b.pts = b.pts + total * 1000\n"
                      "    print(\"size\", b.size, total / 2)\n");
    GPS_CHECK_EQ(First(c), "");
    for (const char* part :
         {"if ((static_cast<int64_t>(buffer.size()) < 10)) {",
          "return GST_FLOW_OK;  // dropped",
          "[[maybe_unused]] int64_t total = 0;",
          "for (i = 0; i < gps_end1; i += 1) {",
          "buffer.setPts(gps_value < 0 ? GST_CLOCK_TIME_NONE : "
          "static_cast<GstClockTime>(gps_value));",
          "g_print(\"%s\\n\", gps_line.c_str());",
          "return src.push(std::move(buffer));\n"}) {
      GPS_CHECK(Contains(c.cpp, part));
    }
  }

  std::puts("-- what it says");
  const std::pair<const char*, const char*> wrong[]{
      {"on frame(f):\n    for p in f.pixels():\n        p.r = amout\n",
       "3:15 error there is no name `amout` (amount)"},
      {"on frame(f):\n    amount = 3\n",
       "2:5 error `amount` is a property: it is set from outside the element "
       "(gst-launch, the "
       "inspector); copy it into a name of your own to change it (my_amount = "
       "amount)"},
      {"on buffer(b):\n    pass\n",
       "1:1 error this element has one hook: `on frame(…)` (frame)"},
      {"on frame(f):\n\tpass\n",
       "2:1 error a tab in the indentation: indent with spaces only"},
      {"on frame(f):\n    drop\n",
       "2:5 error a video filter passes every frame on; to drop buffers, make "
       "the element a "
       "transform"},
      {"on frame(f):\n    return\n    x = 1\n",
       "3:5 warning this line is never reached"},
      {"on frame(f):\n    x = 1\n",
       "2:5 warning `x` is given a value but never used"},
      {"on frame(f):\n    x = 1\n    x = \"a\"\n    print(x)\n",
       "2:5 error `x` is given two kinds of value; one name holds one kind"},
      {"on frame(f):\n    if f.width:\n        pass\n",
       "2:8 error a condition is True or False: compare it, as `x > 0`"},
      {"on frame(f):\n    x = f.width / 0\n    print(x)\n",
       "2:19 error a division by zero"},
      {"on frame(f):\n    x = true\n",
       "2:9 error True and False are written with a capital letter (True)"},
      {"on frame(f):\n    f.width = 3\n",
       "2:5 error `f.width` can be read, not changed"},
      {"on frame(f):\n    for p in f.pixels():\n        p.x = 1\n",
       "3:9 error a pixel's place is where the loop is: it cannot be changed"},
      {"on frame(f):\n    for p in f.pixels():\n        p.red = 1\n",
       "3:11 error a pixel has x, y and its channels r, g, b, a, gray (r)"},
      {"x = 1\n",
       "1:1 error only hooks stand at the left edge: `on frame(f):`, and the "
       "lines of a hook are "
       "indented under it"},
      {"on frame(f):\n    if 1 < 2 < 3:\n        pass\n",
       "2:14 error compare two things at a time: `a < b and b < c`"},
      {"on frame(f):\n    for p in f.pixels():\n        p.a = 1\n",
       "3:9 error none of the input's formats has `a`"},
      {"on frame(f):\n    break\n",
       "2:5 error `break` belongs inside a for or a while"},
  };
  for (const auto& [script, said] : wrong) {
    Spec spec = Filter();
    if (std::string(script).find("p.a") != std::string::npos) {
      spec = Filter("RGBx");
    }
    GPS_CHECK_EQ(First(CompileScript(spec, script)), std::string(said));
  }
  GPS_CHECK(!CompileScript(Filter(), "on frame(f):\n    amount = 3\n").Ok());
  GPS_CHECK(
      CompileScript(Filter(), "on frame(f):\n    amount = 3\n").cpp.empty());

  std::puts("-- cpp: blocks, kinds it does not write, the starter");
  {
    const CompiledScript c =
        CompileScript(Filter(),
                      "on frame(f):\n    n = 0\n    cpp:\n        n = "
                      "f.width() * 2;\n\n        if (n) {}\n");
    GPS_CHECK_EQ(First(c), "");
    GPS_CHECK(
        Contains(c.cpp, "        n = f.width() * 2;\n\n        if (n) {}\n"));
  }
  Spec general = Filter();
  general.ports.push_back(general.ports[0]);
  general.ports.back().name = "other";
  GPS_CHECK_EQ(First(CompileScript(general, "on buffer(b):\n    pass\n")),
               "1:1 error the language writes video and audio filters, "
               "transforms, sources and sinks; write a general element's work "
               "in C++");
  GPS_CHECK(gps::forge::StarterScript(general).empty());
  for (const Spec& kind : {Filter(), Transform(), Audio(), Sink(), Source()}) {
    GPS_CHECK(CompileScript(kind, gps::forge::StarterScript(kind)).Ok());
  }

  std::puts("-- a new filter reads every format it takes");
  for (const auto& [kind, script] :
       {std::pair{gps::forge::Archetype::kVideoFilter,
                  "on frame(f):\n    for p in f.pixels():\n"
                  "        p.r = p.g + p.b\n"},
        std::pair{gps::forge::Archetype::kAudioFilter,
                  "on samples(a):\n    for s in a.samples():\n"
                  "        s.value = 0\n"}}) {
    const CompiledScript c =
        CompileScript(gps::forge::Starter("new_el", "New", kind), script);
    GPS_CHECK(c.Ok() && c.problems.empty());
    GPS_CHECK(!Contains(c.cpp, "it does not read"));
  }

  std::puts("-- an audio filter: samples, their value, the formats");
  {
    const CompiledScript c = CompileScript(
        Audio(),
        "on samples(a):\n    for s in a.samples():\n        if s.channel == 1:"
        "\n            s.value *= amount / 100\n        if s.index > a.count:\n"
        "            break\n");
    GPS_CHECK_EQ(First(c), "");
    GPS_CHECK(Contains(c.cpp, "if (gps_f32 || gps_s16) {"));
    GPS_CHECK(Contains(c.cpp, "gps_put(gps_at, gps_get(gps_at) * ("));
    GPS_CHECK(Contains(c.cpp, "if ((int64_t{gps_c} == 1)) {"));
    GPS_CHECK(Contains(c.cpp, "goto gps_done1;"));
    GPS_CHECK(Contains(c.cpp, "m_inInfo->format() == GST_AUDIO_FORMAT_F32LE"));
    GPS_CHECK(std::count(c.includes.begin(), c.includes.end(), "<cmath>") == 1);
  }
  GPS_CHECK_EQ(
      First(CompileScript(Audio("S16LE,S32LE"),
                          "on samples(a):\n    for s in a.samples():\n        "
                          "s.value = 0\n")),
      "2:5 warning samples() reads S16LE and F32LE only: buffers in other "
      "formats go on unchanged");
  GPS_CHECK_EQ(First(CompileScript(Audio(),
                                   "on samples(a):\n    for s in a.samples():"
                                   "\n        s.channel = 0\n")),
               "3:9 error a sample's place is where the loop is: only its "
               "value can be changed");
  GPS_CHECK_EQ(First(CompileScript(Audio(), "on samples(a):\n    n = a.rat\n")),
               "2:11 error an audio buffer has channels, rate, count (samples "
               "in each channel) and samples() (rate)");
  GPS_CHECK_EQ(First(CompileScript(Audio(), "on samples(a):\n    drop\n")),
               "2:5 error an audio filter passes every buffer on; to drop "
               "buffers, make the element a transform");

  std::puts("-- a sink and a source: the buffer, stop");
  {
    const CompiledScript c =
        CompileScript(Sink(), "on buffer(b):\n    print(b.size)\n");
    GPS_CHECK_EQ(First(c), "");
    GPS_CHECK(Contains(c.cpp, "        return GST_FLOW_OK;\n"));
    GPS_CHECK(!Contains(c.cpp, "src.push"));
    GPS_CHECK_EQ(First(CompileScript(Sink(), "on buffer(b):\n    drop\n")),
                 "2:5 error a sink is where buffers end: there is nothing to "
                 "drop; `return` ends the work early");
    GPS_CHECK_EQ(First(CompileScript(Sink(), "on buffer(b):\n    stop\n")),
                 "2:5 error `stop` ends a source's stream; other elements end "
                 "when their input ends");
  }
  {
    const CompiledScript c = CompileScript(
        Source(), "on buffer(b):\n    if b.index == 10:\n        stop\n");
    GPS_CHECK_EQ(First(c), "");
    GPS_CHECK(Contains(c.cpp, "Buffer buffer = Buffer::allocate(bytes_);"));
    GPS_CHECK(Contains(c.cpp,
                       "if ((gps_index == 10)) {\n            return "
                       "GST_FLOW_EOS;"));
    GPS_CHECK(Contains(c.cpp, "        return src.push(std::move(buffer));\n"));
    GPS_CHECK_EQ(
        First(CompileScript(Sink(), "on buffer(b):\n    n = b.index\n")),
        "2:11 error a buffer has size, pts and duration");
    GPS_CHECK(CompileScript(Source(), "on buffer(b):\n    b.pts = 0\n").Ok());
  }

  std::puts("-- each line of C++ knows its script line");
  {
    const std::string text =
        "on frame(f):\n    n = 1\n    cpp:\n        n += 2;\n    for p in "
        "f.pixels():\n        p.r = n\n";
    const CompiledScript c = CompileScript(Filter(), text);
    GPS_CHECK(c.Ok() &&
              c.lines.size() == static_cast<size_t>(std::count(
                                    c.cpp.begin(), c.cpp.end(), '\n')));
    auto line_of = [&](const std::string& part) {
      size_t at = c.cpp.find(part), number = 0;
      for (size_t i = 0; i < at; ++i) number += c.cpp[i] == '\n';
      return at == std::string::npos ? -1 : c.lines[number];
    };
    GPS_CHECK_EQ(line_of("        n = 1;"), 2);
    GPS_CHECK_EQ(line_of("        n += 2;"), 4);  // the cpp: block's own line
    GPS_CHECK_EQ(line_of("for (int gps_y"), 5);
    GPS_CHECK_EQ(line_of("p[gps_r] = gps_sat(n);"), 6);
    GPS_CHECK_EQ(line_of("return GST_FLOW_OK;"), 1);
    const std::string hole = gps::forge::HoleWith(text, c.cpp);
    int hole_line = 0, n = 0;
    for (size_t i = 0; i < hole.size(); ++i) {
      if (hole.compare(i, 14, "        n += 2") == 0) hole_line = n + 1;
      n += hole[i] == '\n';
    }
    GPS_CHECK_EQ(gps::forge::ScriptLineOf(Filter(), hole, hole_line), 4);
    GPS_CHECK_EQ(gps::forge::ScriptLineOf(Filter(), hole, 2), 2);  // a //| line
    GPS_CHECK_EQ(gps::forge::ScriptLineOf(Filter(), "        int x;\n", 1), 0);
  }

  std::puts("-- the words of each kind: what they say compiles");
  for (const Spec& kind : {Filter(), Transform(), Audio(), Sink(), Source()}) {
    const std::vector<gps::forge::ScriptWord> words = gps::forge::WordsOf(kind);
    GPS_CHECK(!words.empty() && words[0].shape == "hat");
    const std::string hook = words[0].script;
    for (const auto& w : words) {
      if (w.family == "Math" || w.family == "Events") continue;
      std::string body = w.script;
      if (w.shape == "reporter") body = "x = " + w.script + "\nprint(x)";
      if (body.back() == ':') body += "\n    pass";
      std::string text = hook + "\n    n = 0\n    print(n)\n";
      std::string pad = "    ";
      if (!w.inside.empty()) {
        text += pad + w.inside + "\n";
        pad += "    ";
      }
      for (size_t at = 0; at <= body.size();) {
        size_t end = body.find('\n', at);
        if (end == std::string::npos) end = body.size();
        text += pad + body.substr(at, end - at) + "\n";
        at = end + 1;
      }
      const CompiledScript c = CompileScript(kind, text);
      if (!c.Ok()) std::printf("%s\n%s\n", text.c_str(), First(c).c_str());
      GPS_CHECK(c.Ok());
    }
  }
  GPS_CHECK(gps::forge::WordsOf(general).empty());

  std::puts("-- a tree written back: the same script, its comments kept");
  {
    namespace sc = gps::forge::script;
    auto again = [](const std::string& text) {
      std::vector<gps::forge::ScriptProblem> problems;
      const sc::Tree tree = sc::ParseScript(text, problems);
      return problems.empty() ? sc::PrintScript(tree) : "problems";
    };
    const std::string canonical =
        "# brightens the picture\n"
        "on frame(f):  # every frame\n"
        "    # the light part\n"
        "    n = (amount + 1) * 2 - (3 - 1)\n"
        "    if not (n > 3 and n < 9) or n == -(n // 2):\n"
        "        print(\"a \\\"b\\\"\\n\", n % 3, f.width)\n"
        "    elif n >= 4:\n"
        "        pass  # nothing\n"
        "    else:\n"
        "        cpp:\n"
        "            if (n) {\n"
        "\n"
        "              n = 0;  # not a comment of the script\n"
        "            }\n"
        "        # the end of else\n"
        "    for p in f.pixels():\n"
        "        p.r = clamp(p.r + n, 0, 255)\n"
        "    while n > 0:\n"
        "        n -= 1.5e2\n"
        "        break\n"
        "# after\n";
    GPS_CHECK_EQ(again(canonical), canonical);
    GPS_CHECK_EQ(again("on frame(f):\n  x=1+2   #hi\n  y=( x )\n"),
                 "on frame(f):\n    x = 1 + 2  # hi\n    y = x\n");
    sc::Tree empty;
    empty.hooks.emplace_back();
    empty.hooks[0].name = "frame";
    empty.hooks[0].param = "f";
    GPS_CHECK_EQ(sc::PrintScript(empty), "on frame(f):\n    pass\n");
    const CompiledScript c = CompileScript(
        Filter(),
        "on frame(f):\n    # light\n    n = 1  # one\\\n    pass  # x\n");
    GPS_CHECK(Contains(
        c.cpp, "        // light\n        n = 1;  // one\n        // x\n"));
    GPS_CHECK_EQ(First(CompileScript(Transform(),
                                     "on buffer(b):\n    drop\n    # why\n")),
                 "");
  }

  std::puts("-- kept in its hole");
  const std::string script = "on frame(f):\n    pass\n\n    # done\n";
  const std::string hole =
      gps::forge::HoleWith(script, "        return GST_FLOW_OK;\n");
  GPS_CHECK(Contains(
      hole, "        //| on frame(f):\n        //|     pass\n        //|\n"));
  GPS_CHECK_EQ(gps::forge::ScriptIn(hole).value_or(""), script);
  GPS_CHECK(!gps::forge::ScriptIn("        (void)frame;\n"));
  return gps::testing::Finish("script_test");
}
