// examples.h – the pipelines that come with the studio, in their own words.
// Secret: where in its file an example says what it does and how that is read:
// the comment before the pipeline, its title, a line of nothing, its words, a
// line of nothing, "parameter: what it is".
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_EXAMPLES_EXAMPLES_H_
#define GPS_DOC_EXAMPLES_EXAMPLES_H_

#include <string>
#include <string_view>
#include <vector>

namespace gps::doc {

struct Example {
  struct Parameter {
    std::string name, what;
  };
  std::string path;   // absolute
  std::string title;  // "Watch a network camera"; its file's name if it says
                      // nothing
  std::string words;  // what it does; "": it does not say
  std::vector<Parameter> parameters;  // what whoever plays it may say
};

// text: the file's.
Example ExampleOf(const std::string& path, std::string_view text);
// The folder's, by title. Empty: there is none.
std::vector<Example> Examples(const std::string& folder);

}  // namespace gps::doc

#endif  // GPS_DOC_EXAMPLES_EXAMPLES_H_
