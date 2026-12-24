// kind.h – what kind of thing an element is, at a glance.
// Secret: how it is known: from its pads and the words of its class, and by
// name for the few whose class says nothing of it.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_KIND_KIND_H_
#define GPS_MODEL_KIND_KIND_H_

#include "model/catalog/catalog.h"

namespace gps::model {

enum class Kind {
  kSource,    // a pipeline begins here
  kSink,      // and ends here
  kFilter,    // changes what passes
  kCodec,     // compresses, opens, packs for the network
  kQueue,     // lets what follows go its own pace
  kBranch,    // takes apart, or puts together
  kAi,        // looks for something in the picture
  kSound,     // changes sound
  kOwn,       // made by the user, by whoever knows it
  kTemplate,  // a pipeline used as one box, likewise
};

Kind KindOf(const FactoryEntry& factory);

}  // namespace gps::model

#endif  // GPS_MODEL_KIND_KIND_H_
