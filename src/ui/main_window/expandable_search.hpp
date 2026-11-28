#pragma once

#include <QWidget>

namespace sky {

class HorizontalExpand;
class IconButton;
class SearchField;

/**
 * @brief Compact search pill that smoothly expands into a SearchField when activated.
 */
class ExpandableSearch final : public QWidget {
    Q_OBJECT

public:
    explicit ExpandableSearch(QWidget *parent = nullptr);

    void setExpandedWidth(int width);
    void expand(bool focusField = true);
    void collapse(bool animated = true);
    bool isExpanded() const;
    bool hasSearchFocus() const;

    QString text() const;
    void setText(const QString &text);
    void setPlaceholderText(const QString &text);

    QSize sizeHint() const override;

signals:
    void textChanged(const QString &text);
    void expandedChanged(bool expanded);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void syncIconAndField();
    void updateTrailingAction();

    IconButton *m_trigger;
    SearchField *m_field;
    IconButton *m_clear;
    HorizontalExpand *m_expand;
    int m_expandedWidth = 300;
};

}  // namespace sky
