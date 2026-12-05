// The Inspector's Report (Check connections, Convert with Weld locks): in the bottom right corner over the viewport, no
// backdrop — the scene stays usable. Mara, the text, the places (click — the place highlighted), the buttons:
// Auto-fix (its review — blue / orange pins, Accept all / Reject all), Check again, OK; nothing found — "no faults"
// with Convert / Close.
#pragma once
#include "scene/Convert.h"
#include <QFrame>
#include <functional>
#include <vector>

class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;

namespace hm {

class Viewport;
class Scene;

class ReportWindow : public QFrame {
  Q_OBJECT
public:
  ReportWindow(QWidget* host, Viewport* vp, Scene* sc);
  void showProblems(const std::vector<WeldProblem>& problems, bool report);   // (Viewport::weldIssues)
  void runAutoFix();
  void place();                                    // (the host moved / resized)
  void dismiss();                                  // OK / Close
  // the materials' check (29.11): the SmartTextures no material wears, the materials that do not wear their UV set's SmartTexture (their
  // polygons are not painted). A row: its text, a click (the material picked in the library…); fix — set what can be set (null: no Auto-fix);
  // again — check anew
  struct MatIssue { QString text; std::function<void()> click; };
  void showMaterials(const std::vector<MatIssue>& issues, std::function<int()> fix, std::function<void()> again, std::function<void()> library);
  bool materialsShown() const { return isVisible() && matMode_; }
  QStringList materialLines() const { QStringList o; for (const auto& i : mat_) o << i.text; return o; }
signals:
  void convertRequested();
private:
  void setMara(const QString& img);
  QWidget* host_;
  Viewport* vp_;
  Scene* sc_;
  QLabel *mara_, *title_, *text_;
  QListWidget* list_;
  QProgressBar* prog_;
  QPushButton *again_, *convert_, *ok_, *fix_, *accAll_, *rejAll_;
  std::vector<WeldProblem> places_;
  bool afterFix_ = false;
  bool matMode_ = false; std::vector<MatIssue> mat_; std::function<int()> matFix_; std::function<void()> matAgain_, matLib_; class QPushButton* lib_ = nullptr;
};

}  // namespace hm
