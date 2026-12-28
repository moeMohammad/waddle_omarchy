#include "SearchBar.h"

#include "app/Settings.h"
#include "omarchy/Icons.h"
#include "omarchy/Theme.h"
#include "tools/SearchController.h"

#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSpacerItem>
#include <QTimer>
#include <QToolButton>

SearchBar::SearchBar(QWidget* parent) : QWidget(parent)
{
    m_layout = new QHBoxLayout(this);
    setObjectName(QStringLiteral("searchBar"));
    setAttribute(Qt::WA_StyledBackground);
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(tr("Find in document"));
    m_edit->setClearButtonEnabled(true);
    m_edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("dim"));
    m_label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);

    auto* prevButton = new QToolButton(this);
    prevButton->setIcon(omarchyIcon("up"));
    prevButton->setToolTip(tr("Previous match (Shift+F3)"));
    auto* nextButton = new QToolButton(this);
    nextButton->setIcon(omarchyIcon("down"));
    nextButton->setToolTip(tr("Next match (F3)"));
    m_matchCase = new QToolButton(this);
    m_matchCase->setText(QStringLiteral("Aa"));
    m_matchCase->setToolTip(tr("Match case"));
    m_matchCase->setCheckable(true);
    m_matchCase->setChecked(Settings::searchMatchCase());
    m_wholeWord = new QToolButton(this);
    m_wholeWord->setText(tr("Word"));
    m_wholeWord->setToolTip(tr("Whole words only"));
    m_wholeWord->setCheckable(true);
    m_wholeWord->setChecked(Settings::searchWholeWord());
    auto* closeButton = new QToolButton(this);
    closeButton->setIcon(omarchyIcon("close"));
    closeButton->setToolTip(tr("Close (Esc)"));
    m_iconButtons = {prevButton, nextButton, closeButton};

    m_layout->addWidget(m_edit, 1);
    m_layout->addWidget(prevButton);
    m_layout->addWidget(nextButton);
    m_layout->addWidget(m_matchCase);
    m_layout->addWidget(m_wholeWord);
    m_labelGap = new QSpacerItem(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_layout->addSpacerItem(m_labelGap);
    m_layout->addWidget(m_label);
    m_layout->addStretch(1);
    m_layout->addWidget(closeButton);
    scaleUi();

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(250);
    connect(m_debounce, &QTimer::timeout, this, &SearchBar::startSearch);
    connect(m_edit, &QLineEdit::textEdited, m_debounce, qOverload<>(&QTimer::start));
    connect(m_edit, &QLineEdit::returnPressed, this, [this] {
        if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) return previous();
        if (m_debounce->isActive()) startSearch();
        else next();
    });
    connect(m_matchCase, &QToolButton::toggled, this, [this](bool on) {
        Settings::setSearchMatchCase(on);
        if (!m_edit->text().isEmpty()) startSearch();
    });
    connect(m_wholeWord, &QToolButton::toggled, this, [this](bool on) {
        Settings::setSearchWholeWord(on);
        if (!m_edit->text().isEmpty()) startSearch();
    });
    connect(prevButton, &QToolButton::clicked, this, &SearchBar::previous);
    connect(nextButton, &QToolButton::clicked, this, &SearchBar::next);
    connect(closeButton, &QToolButton::clicked, this, &SearchBar::closeBar);
}

void SearchBar::setController(SearchController* controller, std::function<int()> currentPage)
{
    m_controller = controller;
    m_currentPage = std::move(currentPage);
    connect(controller, &SearchController::resultsChanged, this, &SearchBar::updateLabel);
}

void SearchBar::activate()
{
    show();
    m_edit->setFocus();
    m_edit->selectAll();
}

void SearchBar::closeBar()
{
    m_debounce->stop();
    hide();
    m_controller->clear();
    emit closed();
}

void SearchBar::startSearch()
{
    m_debounce->stop();
    SearchOptions options;
    options.matchCase = m_matchCase->isChecked();
    options.wholeWord = m_wholeWord->isChecked();
    m_controller->start(m_edit->text(), m_currentPage(), options);
}

void SearchBar::next()
{
    if (m_controller->needle() != m_edit->text()) return startSearch();
    m_controller->next();
}

void SearchBar::previous()
{
    if (m_controller->needle() != m_edit->text()) return startSearch();
    m_controller->previous();
}

void SearchBar::updateLabel()
{
    if (m_controller->needle().isEmpty()) {
        m_label->clear();
        return;
    }
    const int n = m_controller->count();
    QString text;
    if (n == 0)
        text = m_controller->isRunning() ? tr("Searching…") : tr("No matches");
    else
        text = tr("%1 of %2").arg(m_controller->currentIndex() + 1).arg(n) + (m_controller->isRunning() ? QStringLiteral("…") : QString());
    m_label->setText(text);
}

void SearchBar::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) {
        closeBar();
        return;
    }
    QWidget::keyPressEvent(e);
}

void SearchBar::changeEvent(QEvent* e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::StyleChange && m_edit) scaleUi();
}

void SearchBar::scaleUi()
{
    const ThemeLook& l = look();
    m_layout->setContentsMargins(l.px(8), l.px(5), l.px(8), l.px(5));
    m_layout->setSpacing(l.px(4));
    m_edit->setMinimumWidth(l.px(72));
    m_edit->setMaximumWidth(l.px(360));
    for (QToolButton* b : std::as_const(m_iconButtons)) b->setIconSize(QSize(l.px(18), l.px(18)));
    m_labelGap->changeSize(l.px(6), 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_layout->invalidate();
}
