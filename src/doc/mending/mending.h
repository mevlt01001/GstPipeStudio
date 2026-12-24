// mending.h – puts into a document what its links lack.
// Secret: how it is known that an element put in has helped, and that what was
// put into a link in vain goes again.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_MENDING_MENDING_H_
#define GPS_DOC_MENDING_MENDING_H_

#include <string>
#include <variant>
#include <vector>

#include "doc/problems/problems.h"
#include "doc/session/session.h"
#include "engine/api/api.h"

namespace gps::doc {

struct Mended {
  std::vector<std::string> made;  // "Put videoconvert behind scale"
  std::vector<Problem> left;      // what a check says of it as it is then
};

// Checks, puts in what helps and checks again, until nothing more is known to
// help. Each element put in is a step that can be undone; nothing is saved.
// The string: why it cannot be checked.
std::variant<Mended, std::string> Mend(Session& session,
                                       engine::Catalog& catalog,
                                       const engine::CancelToken& cancel);

}  // namespace gps::doc

#endif  // GPS_DOC_MENDING_MENDING_H_
