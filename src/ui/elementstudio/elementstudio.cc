// elementstudio.cc – see elementstudio.h.
// SPDX-License-Identifier: MIT
#include "ui/elementstudio/elementstudio.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include <QButtonGroup>
#include <QCursor>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPointer>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QString>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "forge/blocks/blocks.h"
#include "forge/parts/parts.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/way/way.h"
#include "forge/workshop/workshop.h"
#include "json/json.h"
#include "qtui/prompt.h"
#include "qtui/splitter.h"
#include "ui/blocksview/blockpalette.h"
#include "ui/blocksview/blocksview.h"
#include "ui/codeview/codeview.h"
#include "ui/definitionform/definitionform.h"
#include "ui/elementstudio/partsview.h"
#include "ui/elementstudio/wayview.h"
#include "ui/panes/logpane.h"
#include "ui/trialview/trialview.h"
#include "wire/wire.h"

namespace gps::ui {
namespace {

constexpr int kReadMs = 300;        // after the last key
constexpr int kCheckMs = 1500;      // the compiler, after the last change
constexpr int kResultHeight = 260;  // the pictures, once there are some
constexpr int kFileMs = 150;        // another editor writes in more than one go

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string Trimmed(std::string text) {
  while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
    text.pop_back();
  }
  return text;
}

int LinesIn(const std::string& text) {
  return static_cast<int>(std::count(text.begin(), text.end(), '\n')) +
         (text.empty() || text.back() == '\n' ? 0 : 1);
}

QToolButton* Button(const char* text, const char* name) {
  auto* b = new QToolButton;
  b->setText(text);
  b->setObjectName(name);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}

QLabel* Title(const char* text) {
  auto* title = new QLabel(text);
  title->setObjectName("PaneTitle");
  return title;
}

QLabel* Hint(const QString& text = {}) {
  auto* hint = new QLabel(text);
  hint->setObjectName("Hint");
  hint->setWordWrap(true);
  return hint;
}

QString Escaped(const std::string& text) { return Q(text).toHtmlEscaped(); }

// The first and the last line that come from this script line; 0, 0: none.
std::pair<int, int> From(const std::vector<int>& lines, int script_line) {
  std::pair<int, int> range{0, 0};
  for (std::size_t i = 0; script_line > 0 && i < lines.size(); ++i) {
    if (lines[i] != script_line) continue;
    if (range.first == 0) range.first = static_cast<int>(i) + 1;
    range.second = static_cast<int>(i) + 1;
  }
  return range;
}

}  // namespace

ElementStudio::ElementStudio(Shared shared, std::string id)
    : shared_(shared),
      id_(std::move(id)),
      draft_(shared.workshop, id_),
      state_(new QLabel),
      check_(Button("Check C++", "BarButton")),
      build_(Button("Build and try", "Primary")),
      palette_(new BlockPalette),
      outline_(new QListWidget),
      left_(new QStackedWidget),
      pages_(new QStackedWidget),
      right_(new QStackedWidget),
      banner_(new QLabel),
      blocks_(new BlocksView),
      script_(new CodeView(CodeView::Language::kScript)),
      made_title_(Title("THE C++ THIS SCRIPT BECOMES")),
      made_(new CodeView(CodeView::Language::kCpp)),
      cards_(new PartsView(PartsView::Look::kCards)),
      file_(new PartsView(PartsView::Look::kFile)),
      start_text_(Hint()),
      start_(Button("Begin with blocks", "Primary")),
      way_(new WayView),
      definition_(new QLabel),
      form_(new DefinitionForm),
      bottom_(new QTabWidget),
      problems_(new QListWidget),
      output_(new LogPane),
      result_(new TrialView),
      whole_(new qtui::Splitter(Qt::Vertical)) {
  auto* upper = new qtui::Splitter(Qt::Horizontal);
  upper->addWidget(Left());
  upper->addWidget(Middle());
  upper->addWidget(Right());
  upper->setStretchFactor(1, 1);
  upper->setSizes({410, 610, 260});
  whole_->addWidget(upper);
  whole_->addWidget(Bottom());
  whole_->setStretchFactor(0, 1);
  whole_->setSizes({560, 130});
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(Bar());
  layout->addWidget(whole_, 1);
  for (QTimer* t : {&read_timer_, &holes_timer_, &check_timer_, &file_timer_}) {
    t->setSingleShot(true);
  }
  Connect();
  Load();
  ShowView(scripted_ ? View::kBlocks : old_ ? View::kCpp : View::kParts);
  script_->document()->clearUndoRedoStacks();
}

ElementStudio::~ElementStudio() {
  if (checking_) *checking_ = true;
}

// ---- the page

QWidget* ElementStudio::Bar() {
  auto* bar = new QWidget;
  bar->setObjectName("StudioBar");
  bar->setAttribute(Qt::WA_StyledBackground);
  auto* layout = new QHBoxLayout(bar);
  layout->setContentsMargins(10, 6, 10, 6);
  layout->setSpacing(4);
  auto* group = new QButtonGroup(this);
  for (const auto& [view, text, tip] :
       {std::tuple{View::kBlocks, "Blocks",
                   "Put the work together from blocks"},
        std::tuple{View::kScript, "Script", "The same work, written"},
        std::tuple{View::kParts, "Parts", "What each part of its C++ does"},
        std::tuple{View::kCpp, "C++", "The whole C++ file"}}) {
    QToolButton* b = Button(text, "ViewButton");
    b->setToolTip(tip);
    b->setCheckable(true);
    group->addButton(b);
    connect(b, &QToolButton::clicked, this, [this, v = view] { ShowView(v); });
    layout->addWidget(b);
    views_[view] = b;
  }
  layout->addSpacing(12);
  layout->addWidget(state_);
  layout->addStretch();
  auto* mine = Button("Open in my editor", "BarButton");
  mine->setToolTip(
      "The C++ file in the program your desktop opens it with; what you save "
      "there is read here");
  connect(mine, &QToolButton::clicked, this, [this] {
    Write();
    shared_.prompt.ShowFile(path_);
  });
  layout->addWidget(mine);
  check_->setToolTip("The compiler looks for mistakes; nothing is built");
  layout->addWidget(check_);
  layout->addWidget(build_);
  return bar;
}

QWidget* ElementStudio::Left() {
  auto* outline = new QWidget;
  outline->setObjectName("Side");
  auto* layout = new QVBoxLayout(outline);
  layout->setContentsMargins(8, 10, 8, 8);
  layout->addWidget(Title("ITS PARTS"));
  layout->addWidget(outline_, 1);
  layout->addWidget(
      Hint("Locked parts are the same for every element of this kind; the "
           "studio writes them from the definition. Those with ✎ are yours."));
  left_->addWidget(palette_);
  left_->addWidget(outline);
  left_->setMinimumWidth(180);
  return left_;
}

QWidget* ElementStudio::Middle() {
  auto* blocks_page = new QWidget;
  auto* blocks_layout = new QVBoxLayout(blocks_page);
  blocks_layout->setContentsMargins(0, 0, 0, 0);
  blocks_layout->setSpacing(0);
  banner_->setObjectName("Banner");
  banner_->setWordWrap(true);
  banner_->hide();
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(blocks_);
  blocks_layout->addWidget(banner_);
  blocks_layout->addWidget(scroll, 1);

  auto* made = new QWidget;
  auto* made_layout = new QVBoxLayout(made);
  made_layout->setContentsMargins(0, 6, 0, 0);
  auto* made_bar = new QHBoxLayout;
  made_bar->setContentsMargins(12, 0, 12, 0);
  made_bar->addWidget(made_title_);
  made_bar->addStretch();
  auto* leave = Button("Go on in C++…", "LinkButton");
  leave->setToolTip("The work is then this C++, yours to change");
  connect(leave, &QToolButton::clicked, this, [this] { LeaveScript(); });
  made_bar->addWidget(leave);
  made_layout->addLayout(made_bar);
  made_layout->addWidget(made_, 1);
  made_->setReadOnly(true);
  auto* script_page = new qtui::Splitter(Qt::Vertical);
  script_page->addWidget(script_);
  script_page->addWidget(made);
  script_page->setSizes({330, 230});

  auto* start = new QWidget;
  auto* start_layout = new QVBoxLayout(start);
  start_layout->setContentsMargins(60, 0, 60, 0);
  start_text_->setAlignment(Qt::AlignCenter);
  start_layout->addStretch();
  start_layout->addWidget(start_text_);
  start_layout->addSpacing(10);
  start_layout->addWidget(start_, 0, Qt::AlignCenter);
  start_layout->addStretch();

  for (QWidget* page : std::initializer_list<QWidget*>{blocks_page, script_page,
                                                       cards_, file_, start}) {
    pages_->addWidget(page);
  }
  return pages_;
}

QWidget* ElementStudio::Right() {
  auto* follow = new QWidget;
  follow->setObjectName("Inspector");
  auto* layout = new QVBoxLayout(follow);
  layout->setContentsMargins(12, 10, 8, 8);
  layout->addWidget(Title("WHAT HAPPENS INSIDE"));
  auto* column = new QWidget;
  auto* column_layout = new QVBoxLayout(column);
  column_layout->setContentsMargins(0, 0, 4, 0);
  column_layout->addWidget(way_);
  column_layout->addSpacing(10);
  auto* row = new QHBoxLayout;
  row->addWidget(Title("DEFINITION"));
  row->addStretch();
  auto* edit = Button("Edit", "LinkButton");
  edit->setAccessibleName("Edit the definition");
  connect(edit, &QToolButton::clicked, this, [this] {
    form_->Show(spec_);
    right_->setCurrentIndex(1);
  });
  row->addWidget(edit);
  column_layout->addLayout(row);
  definition_->setWordWrap(true);
  definition_->setTextFormat(Qt::RichText);
  column_layout->addWidget(definition_);
  column_layout->addStretch();
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(column);
  layout->addWidget(scroll, 1);

  auto* fill = new QWidget;
  fill->setObjectName("Inspector");
  auto* fill_layout = new QVBoxLayout(fill);
  fill_layout->setContentsMargins(12, 10, 8, 8);
  fill_layout->addWidget(Title("DEFINITION"));
  fill_layout->addWidget(form_, 1);
  right_->addWidget(follow);
  right_->addWidget(fill);
  right_->setMinimumWidth(200);
  return right_;
}

QWidget* ElementStudio::Bottom() {
  bottom_->setDocumentMode(true);
  bottom_->tabBar()->setDrawBase(false);
  problems_->setWordWrap(true);
  bottom_->addTab(problems_, "Problems");
  bottom_->addTab(output_, "Build output");
  bottom_->addTab(result_, "Result");
  return bottom_;
}

void ElementStudio::Connect() {
  connect(blocks_, &BlocksView::Changed, this,
          [this](const std::string& script) {
            script_->Replace(script);  // Edited, one step to undo
            ReadScript();              // seen at once
          });
  connect(blocks_, &BlocksView::Refused, this,
          [this](const std::string& why) { Refused(why); });
  connect(blocks_, &BlocksView::LineChosen, this,
          [this](int line) { Choose(line); });
  connect(palette_, &BlockPalette::Taken, this,
          [this](const std::string& entry) {
            if (view_ == View::kBlocks) {
              blocks_->Add(entry);
              return;
            }
            const auto word = json::Parse(entry);
            if (!word || !scripted_) return;
            const std::string shape = word->Find("shape")->text;
            const std::string& text = word->Find("script")->text;
            if (shape == "reporter" || shape == "boolean") {
              script_->insertPlainText(Q(text));
            } else {
              script_->InsertAfterLine(text);
            }
            script_->setFocus();
          });
  connect(script_, &CodeView::Edited, this, [this] { Changed(); });
  connect(script_, &CodeView::LineChosen, this, [this](int line) {
    if (view_ == View::kScript) Choose(line);
  });
  connect(made_, &CodeView::LineChosen, this, [this](int line) {
    if (line <= static_cast<int>(lines_.size())) {
      Choose(lines_[static_cast<std::size_t>(line) - 1]);
    }
  });
  connect(way_, &WayView::LineChosen, this, [this](int line) { Choose(line); });
  for (PartsView* parts : {cards_, file_}) {
    connect(parts, &PartsView::HoleEdited, this,
            [this, parts](const std::string& hole) {
              draft_.Hold(hole, parts->CodeOf(hole)->Code());
              holes_timer_.start(kReadMs);
              emit StateChanged();
            });
    connect(parts, &PartsView::LineChosen, this,
            [this](const std::string& part, int line) {
              const int from = work_lines_ - static_cast<int>(lines_.size());
              if (part != "work" || !scripted_) return;
              if (line > from && line <= work_lines_) {
                Choose(lines_[static_cast<std::size_t>(line - from) - 1]);
              } else if (line < from) {
                Choose(line);  // the script's own lines stand first
              }
            });
  }
  connect(outline_, &QListWidget::itemClicked, this,
          [this](const QListWidgetItem* item) {
            const std::string part =
                item->data(Qt::UserRole).toString().toStdString();
            (view_ == View::kCpp ? file_ : cards_)->Open(part);
          });
  connect(problems_, &QListWidget::itemClicked, this,
          [this](const QListWidgetItem* item) {
            const auto i = static_cast<std::size_t>(problems_->row(item));
            if (i < listed_.size()) Go(Problem(listed_[i]));
          });
  connect(start_, &QToolButton::clicked, this, [this] { BeginScript(); });
  connect(form_, &DefinitionForm::Applied, this, [this] { Apply(); });
  connect(form_, &DefinitionForm::Left, this,
          [this] { right_->setCurrentIndex(0); });
  connect(check_, &QToolButton::clicked, this, [this] {
    bottom_->setCurrentWidget(problems_);
    Check();
  });
  connect(build_, &QToolButton::clicked, this, [this] { Build(); });
  connect(result_, &TrialView::UseWanted, this, [this] { emit UseWanted(); });
  connect(&read_timer_, &QTimer::timeout, this, [this] { ReadScript(); });
  connect(&holes_timer_, &QTimer::timeout, this, [this] {
    WriteDraft();
    ShowProblems();
  });
  connect(&check_timer_, &QTimer::timeout, this, [this] { Check(); });
  connect(&watcher_, &QFileSystemWatcher::fileChanged, this,
          [this] { file_timer_.start(kFileMs); });
  connect(&file_timer_, &QTimer::timeout, this, [this] { FileChanged(); });
}

void ElementStudio::ShowView(View view) {
  view_ = view;
  views_.at(view)->setChecked(true);
  const bool work = view == View::kBlocks || view == View::kScript;
  pages_->setCurrentIndex(work && !scripted_ ? 4 : static_cast<int>(view));
  left_->setCurrentIndex(work && scripted_ ? 0 : 1);
  if (view == View::kScript && scripted_) {
    if (line_ > 0) script_->GoTo(line_);
    script_->setFocus();
  } else if (view == View::kBlocks && scripted_) {
    blocks_->setFocus();
  }
  emit StateChanged();
}

// ---- from the file

void ElementStudio::Load() {
  const wire::ElementScript script = shared_.workshop.Script(id_);
  for (const forge::Entry& e : shared_.workshop.List()) {
    if (e.spec.id != id_) continue;
    spec_ = e.spec;
    path_ = e.source;
  }
  draft_.Know();
  Watch();
  const auto& held = draft_.held();
  const auto mine = held.find("work");  // it stays as it was typed
  const bool my_script = mine != held.end() && mine->second.script;
  if (!draft_.Broken().empty()) {  // what is shown stays, until it is repaired
    ShowSpec();
    ShowProblems();
    return;
  }
  scripted_ = script.language == "script" || my_script;
  old_ = script.hole == forge::kWholeFile;
  ShowSpec();
  if (scripted_) {
    if (!my_script && Trimmed(script_->Code()) != Trimmed(script.script)) {
      script_->ShowCode(script.script);
    }
  } else {
    script_->ShowCode("");
    blocks_->Show("");
    lines_.clear();
    script_problems_.clear();
    script_ok_ = true;
    const bool can = !old_ && !forge::StarterScript(spec_).empty();
    start_text_->setText(
        old_ ? "This element was made before the studio had blocks. All of its "
               "C++ is in the C++ view, to read and to change. For blocks, "
               "make a new element."
        : can
            ? "This element's work is written in C++, so it has no blocks and "
              "no script. You can begin again with blocks: they then take the "
              "place of that C++."
            : "The studio has no blocks for this kind yet: write its work in "
              "C++. The Parts view says what each part does.");
    start_->setVisible(can);
  }
  if (scripted_) ReadScript();
  ShowParts();
  ShowProblems();
}

void ElementStudio::Watch() {
  // Written anew, it is another file to the watcher.
  if (!path_.empty() && !watcher_.files().contains(Q(path_))) {
    watcher_.addPath(Q(path_));
  }
}

void ElementStudio::FileChanged() {
  Watch();
  if (!draft_.Changed()) return;  // our own
  // What is being typed is written, or kept, first; the file is read then.
  if (read_timer_.isActive() || holes_timer_.isActive()) return;
  compiler_problems_.clear();
  Load();
  ShowView(view_);
  check_timer_.start(kCheckMs);
}

void ElementStudio::Changed() {
  read_timer_.start(kReadMs);
  emit StateChanged();
}

void ElementStudio::ReadScript() {
  read_timer_.stop();
  const std::string text = script_->Code();
  const forge::CompiledScript compiled = forge::CompileScript(spec_, text);
  script_ok_ = compiled.Ok();
  script_problems_.clear();
  for (const forge::ScriptProblem& p : compiled.problems) {
    script_problems_.push_back(
        {p.severity == "error", p.message, p.fix, p.line, p.column, "", 0});
  }
  const forge::ScriptBlocks blocks = forge::BlocksOf(spec_, text);
  if (!blocks.json.empty()) {
    blocks_->Show(blocks.json);
    ShowWords(text);
  }
  banner_->setVisible(blocks.json.empty());
  blocks_->setEnabled(!blocks.json.empty());
  if (blocks.json.empty()) {
    banner_->setText(
        Q("The script cannot be read" +
          (blocks.problems.empty()
               ? "."
               : ": line " + std::to_string(blocks.problems[0].line) + ", " +
                     blocks.problems[0].message + ".") +
          " These are its blocks from before; put it right in Script."));
  }
  way_->Show(forge::WayOf(spec_, text));
  made_title_->setText(script_ok_
                           ? "THE C++ THIS SCRIPT BECOMES"
                           : "THE C++ OF THE LAST SCRIPT WITHOUT ERRORS");
  if (script_ok_) {
    made_->ShowCode(Trimmed(compiled.cpp));
    lines_ = compiled.lines;
  }
  draft_.HoldScript(text);
  WriteDraft();
  Choose(line_);
  ShowProblems();
}

void ElementStudio::ShowParts() {
  wire::ElementParts parts = shared_.workshop.PartsOf(id_);
  unread_ = parts.status == "ok" ? "" : parts.message;
  if (!unread_.empty()) return;
  changed_ = parts.changed;
  for (auto& p : parts.parts) {  // what is held, as it was typed
    const auto it = draft_.held().find(p.name);
    if (it != draft_.held().end() && !it->second.script) {
      p.text = it->second.text;
    }
  }
  cards_->Show(parts, scripted_);
  file_->Show(parts, scripted_);
  const QSignalBlocker quiet(outline_);
  outline_->clear();
  for (const auto& p : parts.parts) {
    const int lines = LinesIn(p.text);
    if (p.name == "work") work_lines_ = lines;
    auto* item =
        new QListWidgetItem(Q(p.name + "  ·  " + std::to_string(lines) +
                              (p.kind == "hole" ? "   ✎" : "")),
                            outline_);
    item->setData(Qt::ForegroundRole,
                  p.kind == "hole" ? QVariant() : palette().placeholderText());
    item->setData(Qt::UserRole, Q(p.name));
    item->setToolTip(Q(p.what));
  }
}

void ElementStudio::ShowSpec() {
  const auto kind = static_cast<std::size_t>(forge::Resolved(spec_));
  QString text = "<b>" + Escaped(name()) + "</b><br>" +
                 Escaped(forge::Names<forge::Archetype>()[kind]) + " · " +
                 Escaped(std::string(forge::CostOf(forge::Resolved(spec_))));
  for (const forge::Port& p : spec_.ports) {
    text += "<br><br><b>" +
            QString(p.direction == forge::Direction::kSink ? "In" : "Out") +
            "</b> · " + Escaped(p.name) + "<br>" + Escaped(forge::CapsText(p));
  }
  text += "<br><br><b>Properties</b>";
  if (spec_.properties.empty()) text += "<br>None yet: Edit adds one.";
  for (const forge::Property& p : spec_.properties) {
    text += "<br>" + Escaped(p.name) +
            (p.default_value.empty() ? "" : " = " + Escaped(p.default_value)) +
            (p.min.empty() || p.max.empty()
                 ? ""
                 : " (" + Escaped(p.min) + " – " + Escaped(p.max) + ")");
  }
  definition_->setText(text);
  ShowWords(script_->Code());
  if (!scripted_) way_->Show(forge::WayOf(spec_, ""));
}

// What can be written: the kind's words, the definition's and the script's own.
void ElementStudio::ShowWords(const std::string& script) {
  palette_->Show(forge::PaletteOf(spec_, script));
  std::vector<CodeView::Word> words;
  std::vector<std::string> names;
  for (const forge::ScriptWord& w : forge::WordsOf(spec_, script)) {
    if (w.shape != "hat" && w.script.find('\n') == std::string::npos) {
      words.push_back({w.script, w.words});
    }
  }
  for (const forge::Property& p : spec_.properties) names.push_back(p.name);
  script_->SetWords(words);
  script_->SetNames(names);
}

// ---- following each other

void ElementStudio::Choose(int line) {
  if (choosing_) return;
  choosing_ = true;
  line_ = line;
  blocks_->Choose(line);
  way_->Choose(line);
  if (view_ != View::kScript && scripted_ && line > 0) script_->GoTo(line);
  script_->Light(line, line);
  const auto [first, last] = From(lines_, line);
  made_->Light(first, first == 0 ? -1 : last);
  const int from = work_lines_ - static_cast<int>(lines_.size());
  for (PartsView* parts : {cards_, file_}) {
    parts->Light("work", first == 0 ? 0 : from + first,
                 first == 0 ? -1 : from + last);
  }
  choosing_ = false;
}

void ElementStudio::Go(const Problem& p) {
  if (p.line > 0) {
    ShowView(view_ == View::kBlocks && banner_->isHidden() ? View::kBlocks
                                                           : View::kScript);
    Choose(p.line);
    if (view_ == View::kScript) script_->GoTo(p.line, std::max(1, p.column));
  } else if (!p.part.empty()) {
    if (view_ != View::kParts) ShowView(View::kCpp);
    PartsView* parts = view_ == View::kParts ? cards_ : file_;
    parts->Open(p.part);
    if (CodeView* code = parts->CodeOf(p.part)) {
      code->GoTo(p.part_line);
      code->setFocus();
    }
  }
}

void ElementStudio::Refused(const std::string& why) {
  state_->setText(Q(why));
  state_->setToolTip(Q(why));
  QToolTip::showText(QCursor::pos(), Q(why), this);  // where the eye is
}

std::vector<ElementStudio::Problem> ElementStudio::FileProblems() {
  std::vector<Problem> found;
  const auto add = [&](bool error, std::string what, std::string part = "") {
    Problem& p = found.emplace_back();
    p.error = error;
    p.message = std::move(what);
    p.part = std::move(part);
    p.part_line = 1;
    return &p;
  };
  if (const std::string why = draft_.Broken(); !why.empty()) {
    add(true,
        "The file's `// gps:` lines were changed by hand, so it cannot be "
        "read (" +
            why + ").")
        ->ways = {{"Repair the file", [this] { Repair(); }}};
    return found;  // nothing is written until then
  }
  if (!unread_.empty()) add(false, unread_);
  for (const auto& [hole, h] : draft_.held()) {
    if (h.theirs) {
      add(true, "Another program changed " + hole +
                    " in the file while you wrote here. Nothing is written "
                    "until you choose:")
          ->ways = {{"Keep mine",
                     [this, hole = hole] {
                       draft_.KeepMine(hole);
                       WriteDraft();
                       ShowProblems();
                     }},
                    {"Take the file's", [this, hole = hole] {
                       draft_.TakeTheirs(hole);
                       Load();
                       ShowView(view_);
                     }}};
    } else if (!h.why.empty() && (!h.script || script_ok_)) {
      add(true, "Not written in the file: " + h.why, h.script ? "" : hole);
    }
  }
  for (const std::string& part : changed_) {
    add(false, "The locked part " + part + " was changed by hand.", part)
        ->ways = {{"Put it back", [this] { Repair(); }}};
  }
  return found;
}

void ElementStudio::Repair() {
  const auto answer = shared_.workshop.Restore(id_);
  if (const auto* why = std::get_if<std::string>(&answer)) {
    shared_.prompt.ShowError(*why);
    return;
  }
  Load();
  ShowView(view_);
  check_timer_.start(kCheckMs);
}

void ElementStudio::ShowProblems() {
  problems_->clear();
  std::vector<CodeView::Mark> in_script;
  std::map<std::string, std::vector<CodeView::Mark>> in_parts;
  std::set<int> bad;
  const auto add = [&](const Problem& p) {
    const std::string where =
        p.line > 0 ? "Line " + std::to_string(p.line) + ":  "
        : !p.part.empty()
            ? p.part + ", line " + std::to_string(p.part_line) + ":  "
            : "";
    auto* item = new QListWidgetItem(problems_);
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(6, 3, 6, 3);
    auto* words = new QLabel(Q((p.error ? "✕  " : "!  ") + where + p.message));
    words->setTextFormat(Qt::PlainText);
    layout->addWidget(words);
    for (const auto& [label, act] : p.ways) {
      auto* way = Button("", "LinkButton");
      way->setText(Q(label));
      connect(way, &QToolButton::clicked, this, [this, act = act] {
        QTimer::singleShot(0, this, act);  // this row goes
      });
      layout->addWidget(way);
    }
    // A sure fix is a word to put there; more than a word is advice.
    if (p.column > 0 && !p.fix.empty() &&
        p.fix.find(' ') == std::string::npos) {
      auto* fix = Button("", "LinkButton");
      fix->setText(Q("Change to " + p.fix));
      connect(fix, &QToolButton::clicked, this, [this, p] {
        script_->ReplaceWord(p.line, p.column, p.fix);
        QTimer::singleShot(0, this, [this] { ReadScript(); });  // this row goes
      });
      layout->addWidget(fix);
    } else if (!p.fix.empty()) {
      layout->addWidget(Hint(Q(p.fix)));
    }
    layout->addStretch();
    item->setSizeHint({0, std::max(30, row->sizeHint().height())});
    problems_->setItemWidget(item, row);
    if (p.line > 0) {
      in_script.push_back({p.line, p.column, p.error, p.message});
      if (p.error) bad.insert(p.line);
    }
    if (!p.part.empty()) {
      in_parts[p.part].push_back({p.part_line, 0, p.error, p.message});
    }
  };
  listed_ = FileProblems();
  for (const auto* some : {&script_problems_, &compiler_problems_}) {
    listed_.insert(listed_.end(), some->begin(), some->end());
  }
  for (const Problem& p : listed_) add(p);
  script_->SetMarks(in_script);
  blocks_->SetBad(bad);
  cards_->SetMarks(in_parts);
  file_->SetMarks(in_parts);
  ShowState();
}

int ElementStudio::errors() const {
  return static_cast<int>(
      std::count_if(listed_.begin(), listed_.end(),
                    [](const Problem& p) { return p.error; }));
}

void ElementStudio::ShowState() {
  const auto all = listed_.size();
  QString text =
      all == 0 ? QString("✓ No problems")
               : QString("%1 problem%2").arg(all).arg(all == 1 ? "" : "s");
  if (building_) {
    text += "  ·  building…";
  } else if (checking_) {
    text += "  ·  checking the C++…";
  } else if (!compiler_said_.empty()) {
    text += "  ·  the C++ is not checked";
  }
  state_->setText(text);
  state_->setToolTip(Q(compiler_said_));
  bottom_->setTabText(
      0, all == 0 ? QString("Problems") : QString("Problems (%1)").arg(all));
  const bool no_picture = forge::WhyNoTrial(spec_).has_value();
  build_->setText(no_picture ? "Build" : "Build and try");
  build_->setEnabled(!building_ && !unwritten());
  build_->setToolTip(unwritten() ? "What you wrote last is not in the file: "
                                   "see Problems"
                     : building_ ? "It is being built"
                     : no_picture
                         ? "Makes it an element that pipelines can use"
                         : "Makes it an element that pipelines can use, and "
                           "shows what it does to a test picture");
  check_->setEnabled(!building_ && !checking_);
  emit StateChanged();
}

// ---- into the file

void ElementStudio::Write() {
  const auto& held = draft_.held();
  const auto work = held.find("work");
  if (scripted_ &&
      (read_timer_.isActive() || (work != held.end() && work->second.script))) {
    ReadScript();
  }
  if (holes_timer_.isActive() || !held.empty()) {
    WriteDraft();
    ShowProblems();
  }
}

void ElementStudio::WriteDraft() {
  holes_timer_.stop();
  const bool outside = draft_.Changed();
  if (draft_.Write()) {
    compiler_problems_.clear();  // of what it was
    check_timer_.start(kCheckMs);
  }
  Watch();
  if (outside) {
    Load();
  } else {
    ShowParts();
  }
}

void ElementStudio::Apply() {
  Write();
  const forge::Spec now = form_->Filled();
  const auto answer = shared_.workshop.Update(id_, now);
  if (const auto* why = std::get_if<std::string>(&answer)) {
    form_->ShowError(*why);
    return;
  }
  right_->setCurrentIndex(0);
  Load();
  check_timer_.start(kCheckMs);
}

void ElementStudio::BeginScript() {
  Write();
  const std::string script = forge::StarterScript(spec_);
  const std::vector<std::string> answers{"Begin with blocks", "Keep the C++"};
  if (shared_.prompt.AskChoice("Begin with blocks",
                               "The C++ of this element's work is then gone.",
                               answers) != answers[0]) {
    return;
  }
  const wire::ElementScript written = shared_.workshop.SetScript(id_, script);
  if (written.status != "ok") {
    shared_.prompt.ShowError(written.message);
    return;
  }
  draft_.TakeTheirs("work");  // its C++, had it not been written
  Load();
  ShowView(view_);
}

void ElementStudio::LeaveScript() {
  Write();
  if (!scripted_ || unwritten()) return;
  const std::vector<std::string> answers{"Go on in C++", "Keep the script"};
  if (shared_.prompt.AskChoice(
          "Go on in C++",
          "The work is then the C++ the script made, and yours to change. Its "
          "blocks and its script are gone.",
          answers) != answers[0]) {
    return;
  }
  const auto answer = shared_.workshop.SetHole(id_, "work", made_->Code());
  if (const auto* why = std::get_if<std::string>(&answer)) {
    shared_.prompt.ShowError(*why);
    return;
  }
  Load();
  ShowView(View::kCpp);
  file_->Open("work");
}

// ---- the compiler

void ElementStudio::Check() {
  check_timer_.stop();
  Write();
  check_timer_.stop();  // Write may have asked for it: it is now
  if (building_) return;
  if (checking_) {  // of what it was: once more after
    *checking_ = true;
    check_again_ = true;
    return;
  }
  checking_ = std::make_shared<std::atomic<bool>>(false);
  auto reply = std::make_shared<wire::ElementReply>();
  ShowState();
  shared_.background.Run(
      [&shop = shared_.workshop, id = id_, stop = checking_, reply] {
        *reply =
            shop.Analyze(id, std::nullopt, [stop] { return stop->load(); });
      },
      [studio = QPointer<ElementStudio>(this), reply] {
        if (!studio) return;
        studio->checking_.reset();
        if (std::exchange(studio->check_again_, false)) {
          studio->check_timer_.start(0);
          return;
        }
        // Typed in meanwhile: another check comes.
        if (studio->read_timer_.isActive() || studio->holes_timer_.isActive()) {
          studio->ShowState();
          return;
        }
        forge::BuildReport report;
        report.ok = reply->status == "ok";
        report.message = reply->message;
        report.diagnostics = reply->diagnostics;
        studio->Built(report);
      });
}

void ElementStudio::Build() {
  Write();
  if (unwritten()) {  // the file has another work than what is seen here
    bottom_->setCurrentWidget(problems_);
    return;
  }
  bottom_->setCurrentWidget(output_);
  emit BuildWanted();
}

void ElementStudio::SetBuilding(bool building) {
  if (building_ == building) return;
  building_ = building;
  if (building) check_timer_.stop();
  ShowState();
}

void ElementStudio::Built(const forge::BuildReport& report) {
  compiler_problems_.clear();
  const wire::ElementParts parts = shared_.workshop.PartsOf(id_);
  for (const wire::ElementDiagnostic& d : report.diagnostics) {
    if (d.severity != "error" && d.severity != "warning") continue;  // a note
    Problem p{
        d.severity == "error", d.message, "", d.script_line, 0, d.part, 0};
    for (const auto& part : parts.parts) {
      if (part.name == d.part) p.part_line = d.line - part.first_line + 1;
    }
    compiler_problems_.push_back(p);
  }
  compiler_said_ =
      !report.ok && report.diagnostics.empty() ? report.message : "";
  ShowProblems();
}

void ElementStudio::Tried(const forge::Trial& trial) {
  result_->Show(trial);
  bottom_->setCurrentWidget(result_);
  QList<int> sizes = whole_->sizes();  // room for the pictures
  const int more = kResultHeight - sizes[1];
  if (more <= 0) return;
  sizes[0] -= more;
  sizes[1] += more;
  whole_->setSizes(sizes);
}

// ---- as a tab

CodeView* ElementStudio::Written() const {
  return view_ == View::kParts ? cards_->Written()
         : view_ == View::kCpp ? file_->Written()
                               : nullptr;
}

std::string ElementStudio::name() const {
  return spec_.long_name.empty() ? id_ : spec_.long_name;
}

bool ElementStudio::idle() const {
  return !read_timer_.isActive() && !holes_timer_.isActive() &&
         !check_timer_.isActive() && !file_timer_.isActive() && !checking_;
}

bool ElementStudio::AskLeave() {
  Write();
  if (!unwritten()) return true;
  std::string why;
  for (const auto& [hole, h] : draft_.held()) why = h.why;
  const std::vector<std::string> answers{"Stay and put it right",
                                         "Leave without it"};
  return shared_.prompt.AskChoice(
             "Leave " + name(),
             "What you wrote last is not in the element: " + why,
             answers) == answers[1];
}

bool ElementStudio::CanUndo() const {
  if (const CodeView* code = Written()) {
    return code->document()->isUndoAvailable();
  }
  return scripted_ && script_->document()->isUndoAvailable();
}

bool ElementStudio::CanRedo() const {
  if (const CodeView* code = Written()) {
    return code->document()->isRedoAvailable();
  }
  return scripted_ && script_->document()->isRedoAvailable();
}

void ElementStudio::Undo() {
  if (CodeView* code = Written()) {
    code->undo();
    return;
  }
  if (!CanUndo()) return;
  script_->undo();
  ReadScript();
}

void ElementStudio::Redo() {
  if (CodeView* code = Written()) {
    code->redo();
    return;
  }
  if (!CanRedo()) return;
  script_->redo();
  ReadScript();
}

}  // namespace gps::ui
