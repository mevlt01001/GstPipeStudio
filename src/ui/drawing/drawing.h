// drawing.h – a pipeline, drawn: its boxes, the links between them, the words
// beside the links; and what of it is where.
// Secret: which piece of it is drawn by what, and what is drawn again when
// something changes: a box only when it looks other than before, a link that
// flows only along its line.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_DRAWING_DRAWING_H_
#define GPS_UI_DRAWING_DRAWING_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include <QGraphicsScene>
#include <QPointF>
#include <QRectF>

#include "doc/arrangement/arrangement.h"
#include "doc/diagram/diagram.h"
#include "doc/pace/pace.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"
#include "ui/boxart/boxart.h"

class QGraphicsRectItem;

namespace gps::ui {

// Two or more elements or references.
using Boxes = std::set<std::string>;
// Nothing, an element or a reference (its name), a link (its src pad), or
// several boxes.
using Selection =
    std::variant<std::monostate, std::string, model::SrcPadKey, Boxes>;
// The boxes of it: none, one or several.
Boxes BoxesIn(const Selection& selection);
Selection Of(const Boxes& boxes);  // the other way

// The pads of each box: an element's templates, a reference's open pads
// (doc::OpenPads). A pad a link names that is not here is drawn too.
using Pads = doc::Pads;
using Kinds = std::map<std::string, model::Kind>;  // by box; none: a filter
using Paces = std::map<std::string, doc::Pace>;
using Marks = std::map<std::string, Mark>;

// Short lines beside a link's middle, and all of it where the mouse rests.
struct LinkNote {
  std::vector<std::string> lines;
  std::string help;
  bool refused = false;  // its two sides did not meet
};
using LinkNotes = std::map<model::SrcPadKey, LinkNote>;

class Drawing : public QGraphicsScene {
 public:
  struct Pad {
    std::string box;
    std::string name;
    bool is_src = false;
    QPointF dot;
  };

  Drawing();
  Drawing(const Drawing&) = delete;
  Drawing& operator=(const Drawing&) = delete;
  ~Drawing() override;

  // Another document, or the same one changed. Its boxes are nowhere until
  // they are Put.
  void Show(const model::Graph& graph, const Pads& pads, const Kinds& kinds);
  const std::map<std::string, doc::BoxSize>& sizes() const { return sizes_; }
  void Put(const doc::Places& places);
  // These boxes, this far from where they were put; their links follow.
  void Lift(const Boxes& boxes, QPointF by);

  // How fast each works; {}: none runs. true: the boxes have other sizes now,
  // and have to be Put again.
  bool ShowPaces(const Paces& paces);
  void ShowMarks(const Marks& marks);
  // One that would lie over a box or another is not drawn; its help is still
  // said.
  void ShowWords(const LinkNotes& notes);
  void Choose(const Selection& selection, const Selection& over);
  void Light(const std::optional<Boxes>& boxes);  // the others fade; none: all
  void Flow(bool on);          // the links: dashes, or a line
  std::vector<QRectF> Pass();  // the dashes go on: where they are
  void Redraw();               // the colours are others

  // Drawn over it by the hand: a rectangle, a link to nowhere yet.
  void ShowBand(const std::optional<QRectF>& band);
  void ShowDrawn(const std::optional<QPointF>& from, QPointF to = {});

  bool empty() const { return boxes_.empty(); }
  QRectF Extent() const;  // all of it
  std::optional<QRectF> RectOf(const Selection& selection) const;
  const Boxes& boxes() const { return names_; }
  Boxes In(const QRectF& area) const;
  bool Has(const model::SrcPadKey& link) const;
  std::optional<QPointF> DotOf(const std::string& box,
                               const std::string& pad) const;
  std::optional<QPointF> MiddleOf(const model::SrcPadKey& link) const;

  std::optional<std::string> BoxAt(QPointF point) const;
  std::optional<Pad> PadAt(QPointF point) const;  // its "+" is the pad's
  std::optional<model::SrcPadKey> LinkAt(QPointF point) const;
  Selection Under(QPointF point) const;
  std::string TipAt(QPointF point) const;

 private:
  class Box;
  class Link;
  class Words;
  class Drawn;

  const Box* Find(const std::string& id) const;
  void Route();  // the links, between the boxes as they are
  void PlaceWords();

  model::Graph graph_;
  std::vector<Box*> boxes_;  // the scene's
  Boxes names_;
  std::vector<Link*> links_;
  std::vector<Words*> words_;
  std::map<std::string, doc::BoxSize> sizes_;
  doc::Places places_;
  LinkNotes notes_;
  Paces paces_;
  Marks marks_;
  std::optional<Boxes> lit_;
  bool flowing_ = false;
  double passed_ = 0;
  QGraphicsRectItem* band_ = nullptr;
  Drawn* drawn_ = nullptr;
};

}  // namespace gps::ui

#endif  // GPS_UI_DRAWING_DRAWING_H_
