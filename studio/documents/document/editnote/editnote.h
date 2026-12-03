// editnote.h – what one user edit of a document says about itself: its words for the support report, the element it
// concerned and whether it only moved or grouped boxes. Whoever makes the change fills it in.
#pragma once

#include <QString>

struct EditNote {
    QString action, linking;    // for the support report
    QString touched;            // the element it concerned: the suspect when the validator dies
    bool presentation = false;  // groups and positions only: committed without any validation
};
