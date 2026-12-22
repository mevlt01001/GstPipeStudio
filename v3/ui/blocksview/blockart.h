// blockart.h – blocks laid out and painted: their shapes, words and places.
// Inside ui.blocksview; the view and the palette draw with it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_BLOCKSVIEW_BLOCKART_H_
#define GPS_V3_UI_BLOCKSVIEW_BLOCKART_H_

#include <set>
#include <string>
#include <vector>

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include "json/json.h"

class QPainter;

namespace gps::ui {

class BlockArt {
 public:
  struct Head {  // a statement: where it is held
    QRectF rect;
    std::string pointer;
    int line = 0;
    bool top = false;  // at the left edge: it is not dragged
    bool hat = false;  // the hook: it stays
  };
  struct Slot {  // a value: where another may go
    QRectF rect;
    std::string pointer;
    std::string text;    // as the script writes it
    bool field = false;  // a click writes in it
    bool lines = false;  // C++: more than one line
  };
  struct Place {  // between two statements
    QPointF at;
    double width = 0;
    std::string body;
    int index = 0;
  };

  // forge::BlocksOf's.
  void LayBlocks(const json::Value& blocks);
  // One statement or value, alone (a palette's).
  void LayOne(const json::Value& block);

  // chosen: the script line ringed, 0 none; bad: those with an error.
  void Paint(QPainter& painter, int chosen, const std::set<int>& bad) const;

  QSizeF size() const { return size_; }
  const std::vector<Head>& heads() const { return heads_; }
  const std::vector<Slot>& values() const { return slots_; }
  const std::vector<Place>& places() const { return places_; }

 private:
  struct Node;  // a value or a word, measured
  struct Item {
    QPainterPath path = {};  // or, when it is empty, words
    QColor fill = {}, pen = {};
    bool dashed = false;
    QString text = {};
    QRectF rect = {};
    bool mono = false;
    int line = 0;  // of a statement's shape: ringed when it is chosen
  };

  Node Word(const QString& text) const;
  Node Field(const std::string& text, const std::string& pointer,
             const std::string& script) const;
  Node ValueNode(const json::Value& v, const std::string& pointer) const;
  std::vector<Node> Sentence(const std::string& phrase, const json::Value& v,
                             const std::string& pointer) const;
  double RowWidth(const std::vector<Node>& row) const;
  double RowHeight(const std::vector<Node>& row) const;
  void DrawRow(const std::vector<Node>& row, double x, double middle,
               const QColor& ink);
  void DrawNode(const Node& node, double x, double middle, const QColor& ink);

  // Each draws at x, y and answers the y below it.
  double Statement(const json::Value& s, const std::string& pointer, double x,
                   double y);
  double Holder(const json::Value& s, const std::string& pointer,
                const std::vector<std::string>& phrases,
                const std::vector<std::string>& bodies, bool edge, double x,
                double y);
  double Body(const json::Value& body, const std::string& pointer, double x,
              double y);
  void Reach(double x, double y);

  std::vector<Item> items_;
  std::vector<Head> heads_;
  std::vector<Slot> slots_;
  std::vector<Place> places_;
  QSizeF size_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_BLOCKSVIEW_BLOCKART_H_
