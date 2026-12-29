#include "BuildBrowser.h"

#include "BuildFiles.h"
#include "GameImages.h"
#include "Lang.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSettings>
#include <QStyle>
#include <QTreeWidget>
#include <QUrl>

#include <nlohmann/json.hpp>

namespace {

enum Column { kName, kHero, kLevel, kDate, kColumns };
constexpr int kPath = Qt::UserRole, kFolder = Qt::UserRole + 1, kSort = Qt::UserRole + 2;
constexpr const char* kSortKey = "buildBrowser/sort";
constexpr int kMostFound = 2000;   // a search or the Move menu over a builds folder set to a whole drive stops here
constexpr int kMostMs = 1500;

// Folders stay on top whichever way the list is sorted; numbers and dates sort as such.
class Row : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem& other) const override {
        const bool mine = data(kName, kFolder).toBool(), its = other.data(kName, kFolder).toBool();
        const QHeaderView* header = treeWidget() ? treeWidget()->header() : nullptr;
        const bool down = header && header->sortIndicatorOrder() == Qt::DescendingOrder;
        if (mine != its) return down ? its : mine;
        const int column = header ? header->sortIndicatorSection() : kName;
        const QVariant a = data(column, kSort), b = other.data(column, kSort);
        if (a.isValid() && b.isValid() && a != b) return a.toLongLong() < b.toLongLong();
        const int order = QString::localeAwareCompare(text(column), other.text(column));
        if (order != 0) return order < 0;
        const int byName = QString::localeAwareCompare(text(kName), other.text(kName));
        return down ? byName > 0 : byName < 0;   // equal ones are always A to Z
    }
};

QString jsonFile(const QString& folder, const QString& name) { return QDir(folder).filePath(name + ".json"); }
bool same(const QString& a, const QString& b) { return QFileInfo(a).absoluteFilePath().compare(QFileInfo(b).absoluteFilePath(), Qt::CaseInsensitive) == 0; }
bool isFolder(const QString& path) { return QFileInfo(path).isDir(); }
QString nameOf(const QString& path) { return isFolder(path) ? QFileInfo(path).fileName() : QFileInfo(path).completeBaseName(); }
QString typed(const QString& name) {   // ".json" typed out of habit is not part of the name
    const QString plain = name.trimmed();
    return plain.endsWith(".json", Qt::CaseInsensitive) ? plain.chopped(5).trimmed() : plain;
}

int buildsIn(const QString& folder) {
    int n = 0;
    for (QDirIterator it(folder, {"*.json"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext() && n < kMostFound; it.next()) ++n;
    return n;
}

}  // namespace

QHash<QString, BuildBrowser::Facts>& BuildBrowser::known() {
    static QHash<QString, Facts> facts;
    return facts;
}

BuildBrowser::BuildBrowser(Mode mode, std::vector<Place> places, const QString& current, Window window, QWidget* parent)
    : QDialog(parent), mode_(mode), places_(std::move(places)), current_(current), window_(std::move(window)) {
    setObjectName("buildBrowser");
    setWindowTitle(mode == Mode::Open ? tr("Open build") : tr("Save build"));
    resize(820, 560);
    if (!window_.trash) window_.trash = [](const QString& path) { return QFile::moveToTrash(path); };
    new QVBoxLayout(this);
    addTop();
    addList();
    addActions();
    reader_ = new QTimer(this);
    reader_->setInterval(0);
    connect(reader_, &QTimer::timeout, this, &BuildBrowser::readNext);

    folder_ = places_.front().folder;
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (!current_.isEmpty() && buildfiles::isIn(current_, places_[i].folder)) {
            place_ = static_cast<int>(i);
            folder_ = QFileInfo(current_).absolutePath();
            break;
        }
    // A first start has no builds of its own: the examples then, as there is nothing else to open.
    if (mode_ == Mode::Open && current_.isEmpty() && places_.size() > 1 && places_[1].kind == Place::Kind::Examples && buildsIn(folder_) == 0) {
        place_ = 1;
        folder_ = places_[1].folder;
    }
    placeButtons_[static_cast<std::size_t>(place_)]->setChecked(true);
    refresh(current_);
    (mode_ == Mode::Save ? static_cast<QWidget*>(name_) : list_)->setFocus();
}

// --- The window ---

QString BuildBrowser::placeName(Place::Kind kind) const {
    return kind == Place::Kind::Mine ? tr("My builds") : kind == Place::Kind::Examples ? tr("Example builds") : tr("Backups");
}

void BuildBrowser::addTop() {
    placeRow_ = new QHBoxLayout;
    auto* group = new QButtonGroup(this);
    for (std::size_t i = 0; i < places_.size(); ++i) {
        auto* b = new QPushButton(placeName(places_[i].kind));
        b->setObjectName(QString("buildPlace%1").arg(static_cast<int>(places_[i].kind)));
        b->setCheckable(true);
        b->setAutoDefault(false);
        b->setVisible(places_.size() > 1);
        group->addButton(b);
        placeButtons_.push_back(b);
        connect(b, &QPushButton::clicked, this, [this, kind = places_[i].kind] { showPlace(kind); });
        placeRow_->addWidget(b);
    }
    placeRow_->addStretch(1);
    search_ = new QLineEdit;
    search_->setObjectName("buildSearch");
    search_->setPlaceholderText(tr("Search builds..."));
    search_->setClearButtonEnabled(true);
    search_->setMinimumWidth(240);
    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(selectedPath()); });
    placeRow_->addWidget(search_);
    static_cast<QVBoxLayout*>(layout())->addLayout(placeRow_);

    auto* row = new QHBoxLayout;
    crumbs_ = new QLabel;
    crumbs_->setObjectName("buildCrumbs");
    crumbs_->setTextFormat(Qt::RichText);
    connect(crumbs_, &QLabel::linkActivated, this, [this](const QString& link) {
        QString to = place().folder;
        const QStringList parts = QDir(to).relativeFilePath(folder_).split('/', Qt::SkipEmptyParts);
        for (int i = 0; i < link.toInt() && i < parts.size(); ++i) to = QDir(to).filePath(parts[i]);
        showFolder(to);
    });
    theme::onChange(crumbs_, [this] {
        if (list_) showCrumbs();
    });
    newFolder_ = new QPushButton(tr("New folder..."));
    newFolder_->setAutoDefault(false);
    connect(newFolder_, &QPushButton::clicked, this, &BuildBrowser::askNewFolder);
    row->addWidget(crumbs_, 1);
    row->addWidget(newFolder_);
    static_cast<QVBoxLayout*>(layout())->addLayout(row);
}

void BuildBrowser::addList() {
    list_ = new QTreeWidget;
    list_->setObjectName("buildList");
    list_->setHeaderLabels({tr("Build"), tr("Hero"), tr("Level"), tr("Last edited")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setAlternatingRowColors(true);
    list_->setIconSize(QSize(24, 24));
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    QHeaderView* header = list_->header();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(kName, QHeaderView::Stretch);
    header->setSectionResizeMode(kHero, QHeaderView::Interactive);
    header->resizeSection(kHero, 230);
    header->resizeSection(kLevel, 70);
    header->resizeSection(kDate, 150);
    const QStringList sort = QSettings().value(kSortKey).toString().split(' ');
    const int column = sort.size() == 2 ? std::clamp(sort[0].toInt(), 0, kColumns - 1) : int(kDate);
    header->setSortIndicator(column, sort.size() == 2 && sort[1] == "up" ? Qt::AscendingOrder : Qt::DescendingOrder);
    list_->setSortingEnabled(true);
    connect(header, &QHeaderView::sortIndicatorChanged, this, [](int by, Qt::SortOrder order) {
        QSettings().setValue(kSortKey, QString("%1 %2").arg(by).arg(order == Qt::AscendingOrder ? "up" : "down"));
    });
    connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] {
        updateButtons();
        if (name_ && selected() && !isFolder(selectedPath())) name_->setText(nameOf(selectedPath()));
    });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* row) { activate(row); });
    connect(list_, &QWidget::customContextMenuRequested, this, &BuildBrowser::showRowMenu);
    static_cast<QVBoxLayout*>(layout())->addWidget(list_, 1);

    empty_ = new QLabel;
    empty_->setAlignment(Qt::AlignCenter);
    theme::onChange(empty_, [this] { empty_->setStyleSheet("color: " + theme::css(theme::current().muted) + ";"); });
    static_cast<QVBoxLayout*>(layout())->addWidget(empty_);
}

void BuildBrowser::addActions() {
    auto* outer = static_cast<QVBoxLayout*>(layout());
    auto button = [this](const QString& text, const char* name) {
        auto* b = new QPushButton(text);
        b->setObjectName(name);
        b->setAutoDefault(false);
        return b;
    };
    if (mode_ == Mode::Save) {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Build name:")));
        name_ = new QLineEdit;
        name_->setObjectName("buildName");
        connect(name_, &QLineEdit::textChanged, this, &BuildBrowser::updateButtons);
        row->addWidget(name_, 1);
        outer->addLayout(row);
    }
    auto* row = new QHBoxLayout;
    rename_ = button(tr("Rename..."), "buildRename");
    copy_ = button(tr("Copy"), "buildCopy");
    move_ = button(tr("Move to"), "buildMove");
    delete_ = button(tr("Delete..."), "buildDelete");
    moveMenu_ = new QMenu(move_);
    move_->setMenu(moveMenu_);
    connect(moveMenu_, &QMenu::aboutToShow, this, &BuildBrowser::fillMoveMenu);
    connect(rename_, &QPushButton::clicked, this, &BuildBrowser::askRename);
    connect(copy_, &QPushButton::clicked, this, [this] { makeCopy(selectedPath()); });
    connect(delete_, &QPushButton::clicked, this, &BuildBrowser::askRemove);
    for (QPushButton* b : {rename_, copy_, move_, delete_}) row->addWidget(b);
    row->addStretch(1);
    auto* other = button(tr("Other folder..."), "buildOther");
    other->setToolTip(tr("Pick a file anywhere on this PC. Opens a Windows window, which shows your folders and their names."));
    connect(other, &QPushButton::clicked, this, &BuildBrowser::otherFolder);
    auto* cancel = button(tr("Cancel"), "buildCancel");
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    ok_ = button(mode_ == Mode::Open ? tr("Open") : tr("Save"), "buildOk");
    ok_->setDefault(true);
    connect(ok_, &QPushButton::clicked, this, &BuildBrowser::accept);
    row->addWidget(other);
    row->addWidget(cancel);
    row->addWidget(ok_);
    outer->addLayout(row);
}

// --- What it shows ---

void BuildBrowser::showPlace(Place::Kind kind) {
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (places_[i].kind == kind) {
            place_ = static_cast<int>(i);
            placeButtons_[i]->setChecked(true);
            showFolder(places_[i].folder);
            return;
        }
}

void BuildBrowser::showFolder(const QString& folder) {
    const QString from = folder_;
    folder_ = buildfiles::isIn(folder, place().folder) && isFolder(folder) ? QFileInfo(folder).absoluteFilePath() : place().folder;
    {
        const QSignalBlocker quiet(search_);
        search_->clear();
    }
    refresh(from);   // going up, the folder left is the row picked
}

void BuildBrowser::setName(const QString& name) {
    if (!name_) return;
    name_->setText(name);
    name_->selectAll();
}

QString BuildBrowser::folderName(const QString& path) const {
    static const QRegularExpression digits(" \\([0-9a-f]{6}\\)$");
    QString name = QFileInfo(path).fileName();
    return place().kind == Place::Kind::Backups ? name.remove(digits) : name;
}

void BuildBrowser::showCrumbs() {
    const QString style = "style='text-decoration: none; color: " + theme::css(theme::current().link) + "'";
    QStringList names{placeName(place().kind)};
    QString at = place().folder;
    for (const QString& part : QDir(at).relativeFilePath(folder_).split('/', Qt::SkipEmptyParts))
        if (part != ".") names << folderName(at = QDir(at).filePath(part));
    QStringList shown;
    for (int i = 0; i < names.size(); ++i) {
        const QString name = names[i].toHtmlEscaped();
        shown << (i + 1 == names.size() ? "<b>" + name + "</b>" : QString("<a %1 href='%2'>%3</a>").arg(style).arg(i).arg(name));
    }
    crumbs_->setText(shown.join(QString(" &nbsp;") + QChar(0x203A) + "&nbsp; "));
}

void BuildBrowser::refresh(const QString& keep) {
    reader_->stop();
    unread_.clear();
    rows_.clear();
    {
        const QSignalBlocker quiet(list_);
        list_->setSortingEnabled(false);
        list_->clear();
        const QString find = search_->text().trimmed();
        if (find.isEmpty()) {
            const QDir dir(folder_);
            for (const QFileInfo& f : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) addFolderRow(f.absoluteFilePath());
            for (const QFileInfo& f : dir.entryInfoList({"*.json"}, QDir::Files)) addBuildRow(f.absoluteFilePath());
        } else {   // everywhere in the place, by the build's or its folder's name
            const QDir root(place().folder);
            QElapsedTimer clock;
            clock.start();
            for (QDirIterator it(root.path(), {"*.json"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext() && rows_.size() < kMostFound && clock.elapsed() < kMostMs;) {
                const QString path = it.next();
                if (root.relativeFilePath(path).chopped(5).contains(find, Qt::CaseInsensitive)) addBuildRow(QFileInfo(path).absoluteFilePath());
            }
        }
        list_->setSortingEnabled(true);
    }
    showCrumbs();
    empty_->setVisible(rows_.isEmpty());
    empty_->setText(!search_->text().trimmed().isEmpty()        ? tr("No build matches the search.")
                    : place().kind == Place::Kind::Backups      ? tr("No backups yet: Save keeps the version it replaces here.")
                                                                : tr("No builds in this folder."));
    if (!keep.isEmpty()) select(keep);
    updateButtons();
    if (!unread_.isEmpty()) reader_->start();
}

void BuildBrowser::addFolderRow(const QString& path) {
    auto* row = new Row(list_);
    row->setText(kName, folderName(path));
    row->setData(kName, kPath, path);
    row->setSizeHint(kName, QSize(0, 30));   // the same with and without a portrait
    row->setData(kName, kFolder, true);
    row->setIcon(kName, style()->standardIcon(QStyle::SP_DirIcon));
    const int builds = static_cast<int>(QDir(path).entryList({"*.json"}, QDir::Files).size());
    row->setText(kHero, place().kind == Place::Kind::Backups ? tr("Versions: %1").arg(builds) : tr("Builds: %1").arg(builds));
    row->setForeground(kHero, theme::current().muted);
    rows_[path] = row;
}

void BuildBrowser::addBuildRow(const QString& path) {
    auto* row = new Row(list_);
    const QFileInfo file(path);
    QString name = file.completeBaseName();
    if (place().kind == Place::Kind::Backups)   // a version is named by when it was replaced (BuildFiles.cpp)
        if (const QDateTime at = QDateTime::fromString(name, "yyyy-MM-dd HH-mm-ss-zzz"); at.isValid())
            name = tr("Replaced %1").arg(QLocale().toString(at, QLocale::ShortFormat));
    if (!search_->text().trimmed().isEmpty() && !same(file.absolutePath(), place().folder)) {
        QStringList in;
        QString at = place().folder;
        for (const QString& part : QDir(at).relativeFilePath(file.absolutePath()).split('/', Qt::SkipEmptyParts)) in << folderName(at = QDir(at).filePath(part));
        name = in.join(" / ") + " / " + name;
    }
    row->setText(kName, name);
    row->setData(kName, kPath, path);
    row->setSizeHint(kName, QSize(0, 30));   // the same with and without a portrait
    row->setText(kDate, QLocale().toString(file.lastModified(), QLocale::ShortFormat));
    row->setData(kDate, kSort, file.lastModified().toMSecsSinceEpoch());
    if (!current_.isEmpty() && same(path, current_)) {
        QFont bold = row->font(kName);
        bold.setBold(true);
        row->setFont(kName, bold);
        row->setToolTip(kName, tr("The build open now"));
    }
    rows_[path] = row;
    const auto facts = known().constFind(path);
    if (facts != known().constEnd() && facts->stamp == file.lastModified().toMSecsSinceEpoch()) fillFacts(row, *facts);
    else unread_ << path;
}

// A build is read whole for its hero and level (~1 ms), so a full folder is filled in while the window is already up.
void BuildBrowser::readNext() {
    QElapsedTimer clock;
    clock.start();
    while (!unread_.isEmpty() && clock.elapsed() < 8) {
        const QString path = unread_.takeFirst();
        Facts facts;
        facts.stamp = QFileInfo(path).lastModified().toMSecsSinceEpoch();
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray text = file.readAll();
            const nlohmann::json build = nlohmann::json::parse(text.cbegin(), text.cend(), nullptr, false);
            try {
                if (build.is_object() && (build.contains("skills") || build.contains("hero") || build.contains("items"))) {
                    facts.hero = QString::fromStdString(build.value("hero", std::string())).split('|').last();
                    if (const auto traits = build.find("traits"); traits != build.end() && traits->is_object()) facts.tree = traits->value("tree", std::string());
                    facts.level = build.value("character_level", 0);
                    facts.ok = true;
                }
            } catch (const nlohmann::json::exception&) {   // a field of another type: shown as not a build
            }
        }
        known()[path] = facts;
        if (QTreeWidgetItem* row = rows_.value(path)) fillFacts(row, facts);
    }
    if (unread_.isEmpty()) reader_->stop();
}

void BuildBrowser::fillFacts(QTreeWidgetItem* row, const Facts& facts) {
    row->setData(kLevel, kSort, facts.level);
    if (!facts.ok || (facts.tree.empty() && facts.hero.isEmpty())) {
        row->setForeground(kHero, theme::current().muted);
        row->setText(kHero, facts.ok ? tr("No hero chosen") : tr("Not a build"));
    } else {
        row->setText(kHero, !facts.tree.empty() && window_.treeTitle ? window_.treeTitle(facts.tree) : lang::name(facts.hero));
        if (!facts.tree.empty()) row->setIcon(kName, QIcon(heroImage(facts.tree)));
    }
    if (facts.level > 0) row->setText(kLevel, QString::number(facts.level));
}

QTreeWidgetItem* BuildBrowser::selected() const {
    const auto rows = list_->selectedItems();
    return rows.isEmpty() ? nullptr : rows.first();
}

QString BuildBrowser::selectedPath() const {
    const QTreeWidgetItem* row = selected();
    return row ? row->data(kName, kPath).toString() : QString();
}

bool BuildBrowser::select(const QString& path) {
    for (auto it = rows_.constBegin(); it != rows_.constEnd(); ++it)
        if (same(it.key(), path)) {
            list_->setCurrentItem(it.value());
            list_->scrollToItem(it.value());
            return true;
        }
    return false;
}

void BuildBrowser::updateButtons() {
    if (!ok_) return;
    const bool any = selected() != nullptr;
    for (QPushButton* b : {rename_, move_, delete_}) b->setEnabled(any && editable());
    copy_->setEnabled(any && editable() && !isFolder(selectedPath()));
    newFolder_->setVisible(editable());
    ok_->setEnabled(mode_ == Mode::Open ? any : !typed(name_->text()).isEmpty());
}

// --- Open and Save ---

void BuildBrowser::activate(QTreeWidgetItem* row) {
    const QString path = row->data(kName, kPath).toString();
    if (isFolder(path)) showFolder(path);
    else accept();
}

void BuildBrowser::accept() {
    if (mode_ == Mode::Open) openPicked();
    else savePicked();
}

void BuildBrowser::openPicked() {
    const QString path = selectedPath();
    if (path.isEmpty()) return;
    if (isFolder(path)) {
        showFolder(path);
        return;
    }
    chosen_ = path;
    QDialog::accept();
}

void BuildBrowser::savePicked() {
    if (list_->hasFocus() && isFolder(selectedPath())) {   // Enter on a folder goes into it
        showFolder(selectedPath());
        return;
    }
    const QString name = typed(name_->text());
    if (const QString why = nameProblem(name); !why.isEmpty()) {
        say(tr("Save build"), why);
        return;
    }
    const QString path = jsonFile(folder_, name);
    if (QFileInfo::exists(path) &&
        QMessageBox::question(this, tr("Save build"), tr("There is already a build named \"%1\" in this folder. Replace it?").arg(name)) != QMessageBox::Yes)
        return;
    chosen_ = path;
    QDialog::accept();
}

void BuildBrowser::otherFolder() {
    const QString start = current_.isEmpty() || buildfiles::isBackup(current_) ? places_.front().folder : QFileInfo(current_).absolutePath();
    const QString path = mode_ == Mode::Open
                             ? QFileDialog::getOpenFileName(this, windowTitle(), start, tr("Build files (*.json)"))
                             : QFileDialog::getSaveFileName(this, windowTitle(), jsonFile(start, typed(name_->text())), tr("Build files (*.json)"));
    if (path.isEmpty()) return;
    chosen_ = path;
    QDialog::accept();
}

void BuildBrowser::keyPressEvent(QKeyEvent* event) {
    const bool typing = search_->hasFocus() || (name_ && name_->hasFocus());
    if (!typing && event->key() == Qt::Key_Backspace && !same(folder_, place().folder)) showFolder(QFileInfo(folder_).absolutePath());
    else if (!typing && event->key() == Qt::Key_Delete && delete_->isEnabled()) askRemove();
    else if (!typing && event->key() == Qt::Key_F2 && rename_->isEnabled()) askRename();
    else QDialog::keyPressEvent(event);
}

// --- Keeping the builds in order ---

void BuildBrowser::say(const QString& title, const QString& text) { QMessageBox::warning(this, title, text); }

QString BuildBrowser::nameProblem(const QString& name) {
    static const QRegularExpression device("^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\\..*)?$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression refused("[<>:\"/\\\\|?*\\x00-\\x1f]");
    if (name.trimmed().isEmpty()) return tr("Type a name first.");
    if (name.contains(refused)) return tr("A name cannot have any of these: %1").arg("< > : \" / \\ | ? *");
    if (name.endsWith('.') || name != name.trimmed()) return tr("A name cannot end with a dot or start or end with a space.");
    if (device.match(name).hasMatch()) return tr("Windows keeps the name \"%1\" for itself. Pick another.").arg(name);
    if (name.size() > 120) return tr("That name is too long.");
    return {};
}

bool BuildBrowser::relocate(const QString& from, const QString& to) {
    const bool folder = isFolder(from);
    if (QFileInfo::exists(to) && !same(from, to)) {
        say(windowTitle(), folder ? tr("There is already a folder named \"%1\" there.").arg(nameOf(to)) : tr("There is already a build named \"%1\" there.").arg(nameOf(to)));
        return false;
    }
    if (!(folder ? QDir().rename(from, to) : QFile::rename(from, to))) {
        say(windowTitle(), tr("Windows could not rename or move \"%1\". Another program may be using it.").arg(nameOf(from)));
        return false;
    }
    buildfiles::moveBackups(from, to);
    if (!current_.isEmpty() && buildfiles::isIn(current_, from))
        current_ = same(current_, from) ? to : QDir(to).filePath(QDir(from).relativeFilePath(QFileInfo(current_).absoluteFilePath()));
    if (window_.moved) window_.moved(from, to);
    return true;
}

bool BuildBrowser::rename(const QString& path, const QString& name) {
    const QString plain = isFolder(path) ? name.trimmed() : typed(name);
    if (const QString why = nameProblem(plain); !why.isEmpty()) {
        say(windowTitle(), why);
        return false;
    }
    const QString folder = QFileInfo(path).absolutePath(), to = isFolder(path) ? QDir(folder).filePath(plain) : jsonFile(folder, plain);
    if (!relocate(path, to)) return false;
    refresh(to);
    return true;
}

bool BuildBrowser::moveTo(const QString& path, const QString& folder) {
    if (same(QFileInfo(path).absolutePath(), folder) || (isFolder(path) && buildfiles::isIn(folder, path))) return false;
    if (!relocate(path, QDir(folder).filePath(QFileInfo(path).fileName()))) return false;
    refresh();
    return true;
}

bool BuildBrowser::makeCopy(const QString& path) {
    if (path.isEmpty() || isFolder(path)) return false;
    const QString folder = QFileInfo(path).absolutePath();
    QString to = jsonFile(folder, tr("%1 (copy)").arg(nameOf(path)));
    for (int i = 2; QFileInfo::exists(to); ++i) to = jsonFile(folder, tr("%1 (copy %2)").arg(nameOf(path)).arg(i));
    if (!QFile::copy(path, to)) {
        say(windowTitle(), tr("\"%1\" could not be copied.").arg(nameOf(path)));
        return false;
    }
    refresh(to);
    return true;
}

bool BuildBrowser::makeFolder(const QString& name) {
    const QString plain = name.trimmed(), path = QDir(folder_).filePath(plain);
    QString why = nameProblem(plain);
    if (why.isEmpty() && QFileInfo::exists(path)) why = tr("There is already a folder named \"%1\" there.").arg(plain);
    if (why.isEmpty() && !QDir().mkpath(path)) why = tr("The folder could not be made.");
    if (!why.isEmpty()) {
        say(windowTitle(), why);
        return false;
    }
    showFolder(folder_);
    select(path);
    return true;
}

bool BuildBrowser::remove(const QString& path) {
    if (path.isEmpty() || !editable() || same(path, place().folder)) return false;
    if (!window_.trash(path)) {
        say(windowTitle(), tr("\"%1\" could not be moved to the Recycle Bin.").arg(nameOf(path)));
        return false;
    }
    if (window_.deleted) window_.deleted(path);
    refresh();
    return true;
}

void BuildBrowser::askRename() {
    const QString path = selectedPath();
    if (path.isEmpty()) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, nameOf(path), &ok);
    if (ok && name != nameOf(path)) rename(path, name);
}

void BuildBrowser::askNewFolder() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New folder"), tr("Folder name:"), QLineEdit::Normal, {}, &ok);
    if (ok) makeFolder(name);
}

void BuildBrowser::askRemove() {
    const QString path = selectedPath();
    if (path.isEmpty()) return;
    const QString text = isFolder(path) ? tr("Move the folder \"%1\" with everything in it to the Recycle Bin? Builds in it: %2").arg(nameOf(path)).arg(buildsIn(path))
                                        : tr("Move \"%1\" to the Recycle Bin?").arg(nameOf(path));
    if (QMessageBox::question(this, tr("Delete"), text) == QMessageBox::Yes) remove(path);
}

QStringList BuildBrowser::foldersUnder(const QString& root) const {
    QStringList found;
    QElapsedTimer clock;
    clock.start();
    for (QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext() && found.size() < 200 && clock.elapsed() < kMostMs;)
        found << QDir(root).relativeFilePath(it.next());
    found.sort(Qt::CaseInsensitive);
    return found;
}

void BuildBrowser::fillMoveMenu() {
    moveMenu_->clear();
    const QString path = selectedPath();
    if (path.isEmpty()) return;
    auto add = [this, path](const QString& name, const QString& folder) {
        if (same(QFileInfo(path).absolutePath(), folder) || (isFolder(path) && buildfiles::isIn(folder, path))) return;
        connect(moveMenu_->addAction(QString(name).replace("&", "&&")), &QAction::triggered, this, [this, path, folder] { moveTo(path, folder); });
    };
    const QString root = place().folder;
    add(placeName(place().kind), root);
    for (const QString& folder : foldersUnder(root)) add(QString(folder).replace("/", " / "), QDir(root).filePath(folder));
    if (moveMenu_->isEmpty()) moveMenu_->addAction(tr("(Make a folder first)"))->setEnabled(false);
}

void BuildBrowser::showRowMenu(const QPoint& at) {
    QTreeWidgetItem* row = list_->itemAt(at);
    if (!row) return;
    const QString path = row->data(kName, kPath).toString();
    QMenu menu(this);
    connect(menu.addAction(isFolder(path) || mode_ == Mode::Open ? tr("Open") : tr("Save over it")), &QAction::triggered, this, [this, row] { activate(row); });
    if (editable()) {
        connect(menu.addAction(rename_->text()), &QAction::triggered, this, &BuildBrowser::askRename);
        if (!isFolder(path)) connect(menu.addAction(copy_->text()), &QAction::triggered, copy_, &QPushButton::click);
        connect(menu.addAction(delete_->text()), &QAction::triggered, this, &BuildBrowser::askRemove);
    }
    menu.addSeparator();
    QAction* explorer = menu.addAction(tr("Show in File Explorer"));   // to send the file to a friend
    connect(explorer, &QAction::triggered, this, [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); });
    menu.exec(list_->viewport()->mapToGlobal(at));
}
