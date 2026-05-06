//
// Created by ben domnick on 5/6/26.
//

#ifndef HEARTPRINT_STATUSWINDOW_H
#define HEARTPRINT_STATUSWINDOW_H

#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

class StatusWindow : public QWidget
{
    Q_OBJECT
public:
    explicit StatusWindow(QWidget *parent = nullptr);

public slots:
    void setStatus(const QString &text, const QString &detail = QString());
    void setBusy(bool busy);
    void setMeasurementCount(int n);
    void appendLog(const QString &line);
    void setReportPath(const QString &path);

signals:
    void openReportRequested(const QString &path);

private:
    QLabel *statusLabel = nullptr;
    QLabel *detailLabel = nullptr;
    QLabel *countLabel = nullptr;
    QPlainTextEdit *logView = nullptr;
    QProgressBar *spinner = nullptr;
    QPushButton *openButton = nullptr;
    QString reportPath_;
};

#endif //HEARTPRINT_STATUSWINDOW_H