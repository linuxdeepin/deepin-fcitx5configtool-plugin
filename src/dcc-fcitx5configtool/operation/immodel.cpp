// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "immodel.h"

#include "xkbrules.h"
#include "languageutil.h"

#include <QCollator>
#include <QDebug>
#include <QLocale>
#include <QLoggingCategory>
#include <QObject>

Q_LOGGING_CATEGORY(fcitx5IMModel, "fcitx5.configtool.immodel")

namespace deepin {
namespace fcitx5configtool {
using namespace fcitx;

static QString imLanguageName(const QString &uniqueName, const QString &langCode)
{
    qCDebug(fcitx5IMModel) << "imLanguageName called for uniqueName:" << uniqueName << "langCode:" << langCode;
    const auto &xkbrules = XkbRules::instance();
    QString langName;

    if (uniqueName.startsWith("keyboard-")) {
        auto layout = xkbrules.findLayout(uniqueName);
        langName = layout.description;
        qCDebug(fcitx5IMModel) << "Is a keyboard layout, description:" << langName;
    }

    if (!langName.isEmpty()) {
        qCDebug(fcitx5IMModel) << "Returning translated layout description:" << langName;
        return XkbRules::tr(langName);
    }

    if (langCode.isEmpty()) {
        qCWarning(fcitx5IMModel) << "langCode is empty, returning 'Unknown'";
        return QObject::tr("Unknown");
    } else if (langCode == "*") {
        qCDebug(fcitx5IMModel) << "langCode is '*', returning 'Multilingual'";
        return QObject::tr("Multilingual");
    }

    langName = languageName(langCode);
    if (langName.isEmpty()) {
        langName = QLocale(langCode).nativeLanguageName();
    }
    if (langName.isEmpty()) {
        langName = QObject::tr("Unknown");
        qCInfo(fcitx5IMModel) << "NOTICE: uniqueName [%s] not found name. unknown.",
            uniqueName.toStdString().c_str();
    }

    qCDebug(fcitx5IMModel) << "Returning language name:" << langName;
    return langName;
}

IMProxyModel::IMProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0);
}

void IMProxyModel::setFilterText(const QString &text)
{
    qCInfo(fcitx5IMModel) << "Setting filter text to:" << text;
    if (filterText_ != text) {
        filterText_ = text;
        invalidate();
    }
}

void IMProxyModel::setShowOnlyCurrentLanguage(bool show)
{
    qCInfo(fcitx5IMModel) << "Setting show only current language to:" << show;
    if (showOnlyCurrentLanguage_ != show) {
        showOnlyCurrentLanguage_ = show;
        invalidate();
    }
}

void IMProxyModel::filterIMEntryList(
        const FcitxQtInputMethodEntryList &imEntryList,
        const FcitxQtStringKeyValueList &enabledIMList)
{
    languageSet_.clear();

    QSet<QString> enabledIMs;
    for (const auto &item : enabledIMList) {
        enabledIMs.insert(item.key());
    }
    for (const FcitxQtInputMethodEntry &im : imEntryList) {
        if (enabledIMs.contains(im.uniqueName())) {
            languageSet_.insert(im.languageCode().left(2));
        }
    }
    invalidate();
}

bool IMProxyModel::filterAcceptsRow(int source_row,
                                    const QModelIndex &source_parent) const
{
    qCDebug(fcitx5IMModel) << "filterAcceptsRow called for source_row:" << source_row;
    const QModelIndex index =
            sourceModel()->index(source_row, 0, source_parent);

    return filterIM(index);
}

bool IMProxyModel::filterIM(const QModelIndex &index) const
{
    qCDebug(fcitx5IMModel) << "filterIM called for index:" << index;
    QString uniqueName = index.data(FcitxIMUniqueNameRole).toString();
    QString name = index.data(Qt::DisplayRole).toString();
    QString langCode = index.data(FcitxLanguageRole).toString();

    if (uniqueName == "keyboard-us" && filterText_.isEmpty()) {
        qCDebug(fcitx5IMModel) << "filterIM: keyboard-us is always shown when not searching.";
        return true;
    }

    bool flag = true;
    QString lang = langCode.left(2);
    bool showOnlyCurrentLanguage =
            filterText_.isEmpty() && showOnlyCurrentLanguage_;

    flag =
            flag && (showOnlyCurrentLanguage ? !lang.isEmpty() && (QLocale().name().startsWith(lang) || languageSet_.contains(lang)) : true);
    if (!filterText_.isEmpty()) {
        flag = flag && (name.contains(filterText_, Qt::CaseInsensitive) || uniqueName.contains(filterText_, Qt::CaseInsensitive) || langCode.contains(filterText_, Qt::CaseInsensitive) || imLanguageName(uniqueName, langCode).contains(filterText_, Qt::CaseInsensitive));
    }
    qCDebug(fcitx5IMModel) << "filterIM: Final result for" << uniqueName << "is" << flag;
    return flag;
}

bool IMProxyModel::lessThan(const QModelIndex &left,
                            const QModelIndex &right) const
{
    bool isLeftKeyboard = left.data(FcitxIMUniqueNameRole).toString().startsWith("keyboard-");
    bool isRightKeyboard = right.data(FcitxIMUniqueNameRole).toString().startsWith("keyboard-");

    if (isLeftKeyboard != isRightKeyboard) {
        return !isLeftKeyboard;
    }

    QString l = left.data(Qt::DisplayRole).toString();
    QString r = right.data(Qt::DisplayRole).toString();
    return QCollator().compare(l, r) < 0;
}

FilteredIMModel::FilteredIMModel(Mode mode, QObject *parent)
    : QAbstractListModel(parent), mode_(mode) {
}

QVariant FilteredIMModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= filteredIMEntryList_.size()) {
        return QVariant();
    }

    const FcitxQtInputMethodEntry &imEntry =
            filteredIMEntryList_.at(index.row());

    switch (role) {

    case Qt::DisplayRole:
        return imEntry.name();

    case FcitxRowTypeRole:
        return IMType;

    case FcitxIMUniqueNameRole:
        return imEntry.uniqueName();

    case FcitxLanguageRole:
        return imEntry.languageCode();

    case FcitxIMConfigurableRole:
        return imEntry.configurable();

    case FcitxLanguageNameRole:
        return imLanguageName(imEntry.uniqueName(), imEntry.languageCode());

    case FcitxIMLayoutRole: {
        auto iter = std::find_if(enabledIMList_.begin(), enabledIMList_.end(),
                                 [&imEntry](const FcitxQtStringKeyValue &item) {
                                     return item.key() == imEntry.uniqueName();
                                 });
        if (iter != enabledIMList_.end()) {
            return iter->value();
        }
        return QString();
    }
    case FcitxIMActiveRole:
        return index.row() > 0 ? QString("active") : QString("inactive");

    default:
        return QVariant();
    }
}

int FilteredIMModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return filteredIMEntryList_.count();
}

QHash<int, QByteArray> FilteredIMModel::roleNames() const
{
    return { { Qt::DisplayRole, "name" },
             { FcitxIMUniqueNameRole, "uniqueName" },
             { FcitxLanguageRole, "languageCode" },
             { FcitxLanguageNameRole, "language" },
             { FcitxIMConfigurableRole, "configurable" },
             { FcitxIMLayoutRole, "layout" },
             { FcitxIMActiveRole, "active" } };
}

void FilteredIMModel::filterIMEntryList(
        const FcitxQtInputMethodEntryList &imEntryList,
        const FcitxQtStringKeyValueList &enabledIMList)
{
    qCDebug(fcitx5IMModel) << "Filtering IM entry list with mode:" << mode_
             << "and" << imEntryList.size() << "entries";
    beginResetModel();

    filteredIMEntryList_.clear();
    enabledIMList_ = enabledIMList;

    if (mode_ == CurrentIM) {
        qCDebug(fcitx5IMModel) << "Filtering for CurrentIM mode.";
        QMap<QString, const FcitxQtInputMethodEntry *> nameMap;
        for (auto &imEntry : imEntryList) {
            nameMap.insert(imEntry.uniqueName(), &imEntry);
        }

        for (const auto &im : enabledIMList) {
            if (auto value = nameMap.value(im.key(), nullptr)) {
                filteredIMEntryList_.append(*value);
            }
        }
    } else if (mode_ == AvailIM) {
        qCDebug(fcitx5IMModel) << "Filtering for AvailIM mode.";
        QSet<QString> enabledIMs;
        for (const auto &item : enabledIMList) {
            enabledIMs.insert(item.key());
        }

        for (const FcitxQtInputMethodEntry &im : imEntryList) {
            if (enabledIMs.contains(im.uniqueName())) {
                continue;
            }
            filteredIMEntryList_.append(im);
        }
    }
    endResetModel();
    qCInfo(fcitx5IMModel) << "FilteredIMModel::filterIMEntryList finished. Filtered list now contains" << filteredIMEntryList_.size() << "items.";
}

void FilteredIMModel::move(int from, int to)
{
    qCDebug(fcitx5IMModel) << "Moving IM from" << from << "to" << to;
    if (from < 0 || from >= filteredIMEntryList_.size() || to < 0 || to >= filteredIMEntryList_.size()) {
        qCWarning(fcitx5IMModel) << "Invalid move positions:" << from << "->" << to;
        return;
    }
    beginMoveRows(QModelIndex(), from, from, QModelIndex(),
                  to > from ? to + 1 : to);
    filteredIMEntryList_.move(from, to);
    endMoveRows();
    qCInfo(fcitx5IMModel) << "Finished moving item from" << from << "to" << to;
    Q_EMIT imListChanged(filteredIMEntryList_);
}

void FilteredIMModel::remove(int idx)
{
    qCDebug(fcitx5IMModel) << "Removing IM at index:" << idx;
    if (idx < 0 || idx >= filteredIMEntryList_.size()) {
        qCWarning(fcitx5IMModel) << "Invalid remove index:" << idx;
        return;
    }
    beginRemoveRows(QModelIndex(), idx, idx);
    filteredIMEntryList_.removeAt(idx);
    endRemoveRows();
    qCInfo(fcitx5IMModel) << "Finished removing item at index" << idx;
    Q_EMIT imListChanged(filteredIMEntryList_);
}

}   // namespace fcitx5configtool
}   // namespace deepin
