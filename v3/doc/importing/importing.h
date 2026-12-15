// importing.h – an imported pipeline as a new document.
// Secret (C48): what a document makes of it: a caps filter element becomes the
// caps of a link, the header.
#pragma once

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

model::Graph graphOf(const model::Imported& imported);

}  // namespace gps::doc
