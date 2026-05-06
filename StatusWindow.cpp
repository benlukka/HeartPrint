//
// Created by ben domnick on 5/6/26.
//

#include "StatusWindow.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QTime>
#include <QUrl>
#include <QVBoxLayout>

StatusWindow::StatusWindow(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("HeartPrint");
    resize(560, 420);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(10);

    auto *title = new QLabel("HeartPrint", this);
    {
        QFont f = title->font();
        f.setPointSize(18);
        f.setBold(true);
        title->setFont(f);
    }
    root->addWidget(title);

    statusLabel = new QLabel("Starting up…", this);
    {
        QFont f = statusLabel->font();
        f.setPointSize(13);
        statusLabel->setFont(f);
    }
    root->addWidget(statusLabel);

    detailLabel = new QLabel(this);
    detailLabel->setWordWrap(true);
    detailLabel->setStyleSheet("color: #666;");
    detailLabel->setVisible(false);
    root->addWidget(detailLabel);

    spinner = new QProgressBar(this);
    spinner->setRange(0, 0); // indeterminate
    spinner->setTextVisible(false);
    spinner->setFixedHeight(6);
    root->addWidget(spinner);

    countLabel = new QLabel("No measurements yet.", this);
    countLabel->setStyleSheet("color: #444;");
    root->addWidget(countLabel);

    auto *logLabel = new QLabel("Activity", this);
    {
        QFont f = logLabel->font();
        f.setBold(true);
        logLabel->setFont(f);
    }
    root->addSpacing(4);
    root->addWidget(logLabel);

    logView = new QPlainTextEdit(this);
    logView->setReadOnly(true);
    logView->setStyleSheet(
        "QPlainTextEdit { background:#fafafa; border:1px solid #e2e2e6;"
        " border-radius:4px; font-family: Menlo, Consolas, monospace;"
        " font-size: 11px; }");
    root->addWidget(logView, 1);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch(1);
    openButton = new QPushButton("Open PDF report", this);
    openButton->setEnabled(false);
    connect(openButton, &QPushButton::clicked, this, [this]() {
        if (!reportPath_.isEmpty())
            emit openReportRequested(reportPath_);
    });
    buttonRow->addWidget(openButton);
    root->addLayout(buttonRow);
}

void StatusWindow::setStatus(const QString &text, const QString &detail)
{
    statusLabel->setText(text);
    if (detail.isEmpty()) {
        detailLabel->setVisible(false);
        detailLabel->clear();
    } else {
        detailLabel->setText(detail);
        detailLabel->setVisible(true);
    }
    appendLog(text + (detail.isEmpty() ? QString() : QStringLiteral(" — ") + detail));
}

void StatusWindow::setBusy(bool busy)
{
    spinner->setVisible(busy);
}

void StatusWindow::setMeasurementCount(int n)
{
    if (n <= 0)
        countLabel->setText("No measurements yet.");
    else
        countLabel->setText(QStringLiteral("%1 measurement%2 stored")
                                .arg(n).arg(n == 1 ? "" : "s"));
}

void StatusWindow::appendLog(const QString &line)
{
    const QString stamped = QStringLiteral("[%1]  %2")
                                .arg(QTime::currentTime().toString("HH:mm:ss"))
                                .arg(line);
    logView->appendPlainText(stamped);
}

void StatusWindow::setReportPath(const QString &path)
{
    reportPath_ = path;
    openButton->setEnabled(!path.isEmpty());
}