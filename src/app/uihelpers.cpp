#include "uihelpers.h"

#include "money.h"
#include "texts.h"
#include "theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {
namespace ui {

namespace {

std::function<bool(const QString &)> g_messageHandler;

} // namespace

void setMessageHandlerForTests(std::function<bool(const QString &)> handler)
{
    g_messageHandler = handler;
}

QTableView *tableView(QWidget *parent)
{
    QTableView *table = new QTableView(parent);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setHighlightSections(false);
    table->setTabKeyNavigation(false);
    // Never squeezed below a header and four rows: a page that doesn't fit scrolls instead.
    table->setMinimumHeight(table->horizontalHeader()->sizeHint().height()
                            + 4 * table->verticalHeader()->defaultSectionSize() + 2 * table->frameWidth());
    return table;
}

QStandardItem *cell(const QString &text, bool number, const QVariant &id)
{
    QStandardItem *item = new QStandardItem(text);
    item->setEditable(false);
    if (number)
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (id.isValid())
        item->setData(id, Qt::UserRole);
    return item;
}

qint64 selectedId(QTableView *table)
{
    const QModelIndexList rows = table->selectionModel() ? table->selectionModel()->selectedRows() : QModelIndexList();
    if (rows.isEmpty())
        return 0;
    return rows.first().sibling(rows.first().row(), 0).data(Qt::UserRole).toLongLong();
}

bool selectId(QTableView *table, qint64 id)
{
    QAbstractItemModel *model = table->model();
    if (!model || id == 0)
        return false;
    for (int row = 0; row < model->rowCount(); ++row) {
        const QModelIndex index = model->index(row, 0);
        if (index.data(Qt::UserRole).toLongLong() == id) {
            table->selectRow(row);
            table->scrollTo(index);
            return true;
        }
    }
    return false;
}

QDateEdit *dateEdit(const QDate &date, QWidget *parent)
{
    QDateEdit *edit = new QDateEdit(date, parent);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    return edit;
}

void selectData(QComboBox *combo, const QVariant &data)
{
    const int index = combo->findData(data);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

QString money(const Currency &currency, qint64 minor)
{
    return formatMoney(minor, currency, MoneyLabel::Symbol);
}

QLabel *plainLabel(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    return label;
}

QLabel *headingLabel(const QString &text, QWidget *parent)
{
    QLabel *label = plainLabel(text, parent);
    label->setFont(themeFont(FontStyle::Heading, FontSize::Large));
    label->setProperty("role", QStringLiteral("heading"));
    return label;
}

QLabel *titleLabel(const QString &text, QWidget *parent)
{
    QLabel *label = plainLabel(text, parent);
    label->setFont(themeFont(FontStyle::Heading, FontSize::Normal));
    label->setProperty("role", QStringLiteral("title"));
    return label;
}

QLabel *figureLabel(const QString &text, QWidget *parent)
{
    QLabel *label = plainLabel(text, parent);
    label->setFont(themeFont(FontStyle::Heading, FontSize::Large));
    label->setProperty("role", QStringLiteral("figure"));
    return label;
}

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    QLabel *label = plainLabel(text, parent);
    label->setFont(themeFont(FontStyle::Text, FontSize::Small));
    label->setWordWrap(true);
    label->setProperty("role", QStringLiteral("hint"));
    return label;
}

QLabel *messageLabel(QWidget *parent)
{
    QLabel *label = plainLabel(QString(), parent);
    label->setObjectName(QStringLiteral("message"));
    label->setWordWrap(true);
    label->setVisible(false);
    return label;
}

void setMessage(QLabel *label, const QString &text, bool isError)
{
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText,
                     isError ? themeColor(QStringLiteral("danger")) : QApplication::palette().color(QPalette::WindowText));
    label->setPalette(palette);
    const QString kind = text.isEmpty() ? QString() : isError ? QStringLiteral("error") : QStringLiteral("success");
    if (label->property("kind").toString() != kind) {
        label->setProperty("kind", kind.isEmpty() ? QVariant() : QVariant(kind));
        repolish(label);
    }
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

FitScroll::FitScroll(QWidget *content, QWidget *parent)
    : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(false);
    setWidget(content);
    content->installEventFilter(this);
    viewport()->installEventFilter(this);
}

bool FitScroll::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == widget() && event->type() == QEvent::LayoutRequest)
        || (watched == viewport() && event->type() == QEvent::Resize))
        fit();
    return QScrollArea::eventFilter(watched, event);
}

void FitScroll::fit()
{
    QWidget *content = widget();
    if (!content)
        return;
    const QSize minimum = content->minimumSizeHint().expandedTo(content->minimumSize());
    const QSize size(qMax(viewport()->width(), minimum.width()), qMax(viewport()->height(), minimum.height()));
    if (content->size() != size)
        content->resize(size);
}

QWidget *scrollingContent(QWidget *owner)
{
    QVBoxLayout *layout = new QVBoxLayout(owner);
    layout->setContentsMargins(0, 0, 0, 0);
    QWidget *content = new QWidget;
    FitScroll *scroll = new FitScroll(content);
    scroll->setObjectName(QStringLiteral("tabScroll"));
    scroll->viewport()->setAutoFillBackground(false);
    content->setAutoFillBackground(false);
    layout->addWidget(scroll);
    return content;
}

QWidget *brandBanner(const QString &subtitle, QWidget *parent)
{
    QWidget *banner = new QWidget(parent);
    banner->setObjectName(QStringLiteral("brandBanner"));
    banner->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout *layout = new QHBoxLayout(banner);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(12);
    QLabel *logo = new QLabel;
    logo->setPixmap(logoPixmap(44));
    layout->addWidget(logo);
    QVBoxLayout *text = new QVBoxLayout;
    text->setSpacing(0);
    text->addWidget(headingLabel(T("uihelpers.app_name")));
    if (!subtitle.isEmpty())
        text->addWidget(hintLabel(subtitle));
    layout->addLayout(text, 1);
    return banner;
}

namespace {

void showBox(QWidget *parent, QMessageBox::Icon icon, const QString &message)
{
    if (g_messageHandler) {
        g_messageHandler(message);
        return;
    }
    QMessageBox box(icon, QApplication::applicationDisplayName(), message, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

} // namespace

void showError(QWidget *parent, const QString &message)
{
    showBox(parent, QMessageBox::Warning, message);
}

void showInfo(QWidget *parent, const QString &message)
{
    showBox(parent, QMessageBox::Information, message);
}

bool confirm(QWidget *parent, const QString &question)
{
    if (g_messageHandler)
        return g_messageHandler(question);
    QMessageBox box(QMessageBox::Question, QApplication::applicationDisplayName(), question,
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

QLineEdit *passwordEdit(QWidget *parent)
{
    QLineEdit *edit = new QLineEdit(parent);
    edit->setEchoMode(QLineEdit::Password);
    edit->setMaxLength(256);
    return edit;
}

QFont codeFont()
{
    // Codes and keys need a font whose characters all have the same width; the size follows the theme.
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(themeFont(FontStyle::Text, FontSize::Normal).pointSizeF());
    return font;
}

void prepareDialog(QDialog *dialog)
{
    dialog->setWindowFlags(dialog->windowFlags() & ~Qt::WindowContextHelpButtonHint);
}

QString formatWait(int seconds)
{
    const int s = qMax(0, seconds);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

BusyCursor::BusyCursor()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
}

BusyCursor::~BusyCursor()
{
    QApplication::restoreOverrideCursor();
}

} // namespace ui
} // namespace rm
