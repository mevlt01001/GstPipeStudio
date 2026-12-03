// exportdialog.cpp – single-step dialog for exporting a pipeline as a standalone RuntimeSDK shared library (.so).
#include "exportdialog.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "modulename.h"
#include "pipelinecompiler.h"
#include "theme.h"

ExportDialog::ExportDialog(const QString& defaultModule, const QString& defaultDir, QWidget* parent)
    : QDialog(parent) {
    setObjectName("exportSharedDialog");
    setWindowTitle("Export Shared Library (.so)");
    setFixedWidth(480);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto* heading = new QLabel("Export Shared Library (.so)", this);
    heading->setObjectName("heading");
    root->addWidget(heading);

    auto* sub = new QLabel(
        "Compiles the active pipeline into a standalone C/C++ RuntimeSDK shared library (.so) and generates INTEGRATION.md.",
        this);
    sub->setObjectName("muted");
    sub->setWordWrap(true);
    root->addWidget(sub);

    auto* modLabel = new QLabel("Module name (lowercase letters, digits, underscores)", this);
    root->addWidget(modLabel);
    moduleEdit_ = new QLineEdit(defaultModule, this);
    moduleEdit_->setObjectName("exportModuleEdit");
    moduleEdit_->setPlaceholderText("my_pipeline");
    root->addWidget(moduleEdit_);

    auto* dirLabel = new QLabel("Output folder", this);
    root->addWidget(dirLabel);
    auto* dirRow = new QHBoxLayout;
    dirRow->setSpacing(8);
    dirEdit_ = new QLineEdit(defaultDir, this);
    dirEdit_->setObjectName("exportDirEdit");
    auto* browse = new QPushButton("Browse…", this);
    browse->setObjectName("exportBrowseButton");
    dirRow->addWidget(dirEdit_, 1);
    dirRow->addWidget(browse);
    root->addLayout(dirRow);

    preview_ = new QLabel(this);
    preview_->setObjectName("muted");
    preview_->setWordWrap(true);
    preview_->setFont(Theme::monospaceFont(9));
    root->addWidget(preview_);

    error_ = new QLabel(this);
    error_->setWordWrap(true);
    Theme::setStyle(error_, "color: @error@;");
    error_->hide();
    root->addWidget(error_);

    auto* footer = new QHBoxLayout;
    footer->addStretch(1);
    auto* cancel = new QPushButton("Cancel", this);
    exportBtn_ = new QPushButton("Export .so", this);
    exportBtn_->setObjectName("saveButton");
    exportBtn_->setDefault(true);
    footer->addWidget(cancel);
    footer->addWidget(exportBtn_);
    root->addLayout(footer);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString picked = QFileDialog::getExistingDirectory(this, "Select Output Folder", dirEdit_->text());
        if (!picked.isEmpty()) dirEdit_->setText(picked);
    });
    connect(moduleEdit_, &QLineEdit::textChanged, this, &ExportDialog::refreshPreview);
    connect(dirEdit_, &QLineEdit::textChanged, this, &ExportDialog::refreshPreview);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(exportBtn_, &QPushButton::clicked, this, &QDialog::accept);

    refreshPreview();
}

QString ExportDialog::moduleName() const { return moduleEdit_->text().trimmed(); }
QString ExportDialog::outputDir() const { return dirEdit_->text().trimmed(); }

void ExportDialog::refreshPreview() {
    const QString name = moduleName();
    const QString dir = outputDir();
    const QString err = ModuleName::validate(name);
    const bool validDir = !dir.isEmpty();
    if (!err.isEmpty()) {
        error_->setText(err);
        error_->show();
        preview_->hide();
        exportBtn_->setEnabled(false);
    } else if (!validDir) {
        error_->setText("Choose an output folder.");
        error_->show();
        preview_->hide();
        exportBtn_->setEnabled(false);
    } else {
        error_->hide();
        preview_->setText(QString("Output: %1/lib%2.so\nGuide:  %1/INTEGRATION.md").arg(QDir::toNativeSeparators(dir), name));
        preview_->show();
        exportBtn_->setEnabled(true);
    }
}
