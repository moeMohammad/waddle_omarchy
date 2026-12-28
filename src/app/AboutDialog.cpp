#include "AboutDialog.h"

#include "omarchy/Theme.h"

#include <mupdf/fitz/version.h>

#include <QApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QLabel>
#include <QVBoxLayout>

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("About Waddle"));
    m_layout = new QVBoxLayout(this);

    m_icon = new QLabel(this);
    m_icon->setAlignment(Qt::AlignCenter);
    m_layout->addWidget(m_icon);

    auto* text = new QLabel(this);
    text->setTextFormat(Qt::RichText);
    text->setAlignment(Qt::AlignCenter);
    text->setOpenExternalLinks(true);
    text->setText(tr("<h2>Waddle %1</h2>"
                     "<p>A PDF reader for Omarchy with tabs,<br>annotations and presentation mode.</p>"
                     "<p>Licensed under the GNU AGPL-3.0-or-later.</p>"
                     "<p><a href=\"https://github.com/moeMohammad/waddle_omarchy\">github.com/moeMohammad/waddle_omarchy</a></p>"
                     "<p><small>Built with <a href=\"https://mupdf.com\">MuPDF</a> %2 (© Artifex Software, AGPL-3.0)"
                     "<br>and <a href=\"https://www.qt.io\">Qt</a> %3 (LGPL-3.0).</small></p>")
                      .arg(QStringLiteral(WADDLE_VERSION), QStringLiteral(FZ_VERSION), QString::fromLatin1(qVersion())));
    m_layout->addWidget(text);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_layout->addWidget(buttons);

    scaleUi();
}

bool AboutDialog::event(QEvent* e)
{
    if (e->type() == QEvent::DevicePixelRatioChange && m_icon) scaleUi();
    return QDialog::event(e);
}

void AboutDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::StyleChange && m_icon) scaleUi();
}

void AboutDialog::scaleUi()
{
    const ThemeLook& l = look();
    m_layout->setSpacing(l.px(10));
    const int size = l.px(128);
    m_icon->setPixmap(QApplication::windowIcon().pixmap(QSize(size, size), devicePixelRatioF()));
}
