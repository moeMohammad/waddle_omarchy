#pragma once

#include <QDialog>

class QLabel;
class QVBoxLayout;

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);

protected:
    bool event(QEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    void scaleUi();

    QVBoxLayout* m_layout = nullptr;
    QLabel* m_icon = nullptr;
};
