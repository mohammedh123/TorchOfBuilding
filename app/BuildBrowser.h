#pragma once
// The app's own Open and Save windows for builds (owner, 2026-12-29: Windows' dialogs show a streamer's user folder and
// everything beside the builds). As Path of Building's build list: the builds folder with its folders, each build with its
// hero, level and date, and rename, copy, move and delete in place. Folders are named from the builds folder on ("My
// builds > Rosa"), never by where that is on the PC. Windows' own dialog stays behind "Other folder...".
#include <QDialog>
#include <QHash>
#include <QStringList>

#include <functional>
#include <vector>

class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class BuildBrowser : public QDialog {
    Q_OBJECT

public:
    enum class Mode { Open, Save };
    struct Place {
        enum class Kind { Mine, Examples, Backups };   // only Mine can be changed
        Kind kind = Kind::Mine;
        QString folder;
    };
    struct Window {
        std::function<QString(const std::string& tree)> treeTitle;            // "Rosa2 · Unsullied Blade"
        std::function<void(const QString& from, const QString& to)> moved;    // a build or folder was renamed or moved
        std::function<void(const QString& path)> deleted;
        std::function<bool(const QString& path)> trash;                       // to the Recycle Bin (the window check has its own)
    };
    // `current`: the build open now ("" for none), marked in the list; the window opens on its folder.
    BuildBrowser(Mode mode, std::vector<Place> places, const QString& current, Window window, QWidget* parent);

    void showPlace(Place::Kind kind);
    void showFolder(const QString& folder);   // one in the place shown
    void setName(const QString& name);        // Save's name box
    QString chosen() const { return chosen_; }   // the file picked, once accepted

    // What the buttons do once their questions are answered. False: not done, and a message said why.
    bool rename(const QString& path, const QString& name);
    bool moveTo(const QString& path, const QString& folder);
    bool makeCopy(const QString& path);
    bool makeFolder(const QString& name);
    bool remove(const QString& path);
    bool select(const QString& path);

    // Why Windows would not take it as a file or folder name; empty when it is fine.
    static QString nameProblem(const QString& name);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    struct Facts {   // what the list shows of a build file
        qint64 stamp = 0;
        QString hero;
        std::string tree;
        int level = 0;
        bool ok = false;
    };
    const Place& place() const { return places_[static_cast<std::size_t>(place_)]; }
    QString placeName(Place::Kind kind) const;
    QString folderName(const QString& path) const;   // a backup's folder without its digits
    bool editable() const { return place().kind == Place::Kind::Mine; }
    void addTop();
    void addList();
    void addActions();
    void refresh(const QString& keep = {});
    void showCrumbs();
    void addFolderRow(const QString& path);
    void addBuildRow(const QString& path);
    void readNext();   // the next rows' heroes and levels, a few at a time
    void fillFacts(QTreeWidgetItem* row, const Facts& facts);
    void updateButtons();
    void activate(QTreeWidgetItem* row);
    void accept() override;
    void openPicked();
    void savePicked();
    void otherFolder();
    void askRename();
    void askNewFolder();
    void askRemove();
    void fillMoveMenu();
    void showRowMenu(const QPoint& at);
    bool relocate(const QString& from, const QString& to);
    QStringList foldersUnder(const QString& root) const;
    QTreeWidgetItem* selected() const;
    QString selectedPath() const;
    void say(const QString& title, const QString& text);

    Mode mode_;
    std::vector<Place> places_;
    int place_ = 0;
    QString folder_, current_, chosen_;
    Window window_;
    QHBoxLayout* placeRow_ = nullptr;
    std::vector<QPushButton*> placeButtons_;
    QLabel* crumbs_ = nullptr;
    QLabel* empty_ = nullptr;
    QLineEdit* search_ = nullptr;
    QLineEdit* name_ = nullptr;
    QTreeWidget* list_ = nullptr;
    QPushButton *newFolder_ = nullptr, *rename_ = nullptr, *copy_ = nullptr, *move_ = nullptr, *delete_ = nullptr, *ok_ = nullptr;
    QMenu* moveMenu_ = nullptr;
    QTimer* reader_ = nullptr;
    QStringList unread_;
    QHash<QString, QTreeWidgetItem*> rows_;
    static QHash<QString, Facts>& known();   // by path, kept for the app's run
};
