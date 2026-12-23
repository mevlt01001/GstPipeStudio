// importing.h – an imported pipeline as a new document.
// Secret: what a document makes of it: a caps filter element becomes the caps
// of a link, the header.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_IMPORTING_IMPORTING_H_
#define GPS_DOC_IMPORTING_IMPORTING_H_

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

model::Graph GraphOf(const model::Imported& imported);

}  // namespace gps::doc

#endif  // GPS_DOC_IMPORTING_IMPORTING_H_
