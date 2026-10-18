#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QProcess>
#include <QFile>
#include <QTextBoundaryFinder>
#include <QStandardPaths>
#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QDir>
#include <QRegularExpression>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QScreen>
#include <QCursor>
#include <QThreadPool>
#include <QCommandLineParser>

struct Emoji {
    QString emoji;
    QString label;
    QString shortcode;
    QString shortcodeClean;
    QStringList tokens;
};

class EmojiModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY isLoadingChanged)
public:
    enum Roles { EmojiRole = Qt::UserRole + 1, LabelRole };

    explicit EmojiModel(QObject *parent = nullptr)
        : QAbstractListModel(parent), m_loading(false), m_loaded(false) {}

    int rowCount(const QModelIndex &parent = QModelIndex()) const override {
        return m_data.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() >= m_data.size()) return {};
        const auto &it = m_data.at(index.row());
        if (role == EmojiRole) return it.emoji;
        if (role == LabelRole) return it.label;
        return {};
    }

    QHash<int, QByteArray> roleNames() const override {
        return {
            {EmojiRole, "emoji"},
            {LabelRole, "label"}
        };
    }

    bool isLoading() const { return m_loading; }

    void loadAsync(const QString &path) {
        if (m_loading || m_loaded) return;
        m_loading = true;
        emit isLoadingChanged();

        QThreadPool::globalInstance()->start([this, path]() {
            QVector<Emoji> parsed;
            parsed.reserve(2000);

            QFile f(path);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QByteArray content = f.readAll();
                const char *ptr = content.constData();
                const char *end = ptr + content.size();
                const QRegularExpression re(QStringLiteral("\\s+"));
                while (ptr < end) {
                    const char *eol = static_cast<const char*>(memchr(ptr, '\n', end - ptr));
                    if (!eol) eol = end;
                    QString l = QString::fromUtf8(ptr, eol - ptr).trimmed();
                    ptr = (eol < end) ? eol + 1 : end;
                    if (l.isEmpty()) continue;

                    int sp = l.indexOf(' ');
                    QString e = (sp > 0) ? l.left(sp) : l;
                    QStringList parts = l.toLower().split(re, Qt::SkipEmptyParts);
                    QString sc = parts.size() >= 2 ? parts[1] : QString();
                    QString scClean = sc;
                    scClean.remove(QLatin1Char(':'));

                    QStringList tokens = parts.size() >= 3 ? parts.mid(2) : QStringList();
                    QString label = sc;
                    if (!tokens.isEmpty()) {
                        label += QStringLiteral("  ");
                        label += tokens.mid(0, 2).join(QLatin1Char(' '));
                    }

                    parsed.append({std::move(e), std::move(label), std::move(sc), std::move(scClean), std::move(tokens)});
                }
            }

            QMetaObject::invokeMethod(this, [this, data = std::move(parsed)]() mutable {
                beginResetModel();
                m_data = std::move(data);
                m_loading = false;
                m_loaded = true;
                endResetModel();
                emit isLoadingChanged();
                emit loaded();
            }, Qt::QueuedConnection);
        });
    }

    const Emoji& get(int row) const { return m_data.at(row); }

signals:
    void isLoadingChanged();
    void loaded();

private:
    QVector<Emoji> m_data;
    bool m_loading;
    bool m_loaded;
};

class FilterModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit FilterModel(EmojiModel *source, QObject *parent = nullptr)
        : QSortFilterProxyModel(parent), m_source(source) {
        setSourceModel(source);
        setDynamicSortFilter(true);
    }

    Q_INVOKABLE void setFilter(const QString &query) {
        QString q = query.trimmed().toLower();
        q.remove(QLatin1Char(':'));

        if (m_queryClean == q) return;
        m_queryClean = q;

        if (m_queryClean.isEmpty()) {
            sort(-1);
        } else {
            sort(0);
        }
        invalidate();
    }

    Q_INVOKABLE QString getEmoji(int row) const {
        if (row < 0 || row >= rowCount()) return {};
        return data(index(row, 0), EmojiModel::EmojiRole).toString();
    }

protected:
    bool filterAcceptsRow(int source_row, const QModelIndex &) const override {
        if (m_queryClean.isEmpty()) return true;

        const auto &it = m_source->get(source_row);
        if (it.shortcodeClean.contains(m_queryClean)) return true;
        for (const auto &t : it.tokens) {
            if (t.contains(m_queryClean)) return true;
        }
        return false;
    }

    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override {
        if (m_queryClean.isEmpty()) return left.row() < right.row();

        const int s1 = score(m_source->get(left.row()));
        const int s2 = score(m_source->get(right.row()));
        return (s1 != s2) ? s1 < s2 : left.row() < right.row();
    }

private:
    int score(const Emoji &it) const {
        if (it.shortcodeClean == m_queryClean) return 0;
        if (it.shortcodeClean.startsWith(m_queryClean)) return 1;
        if (it.shortcodeClean.contains(m_queryClean)) return 2;

        for (const auto &t : it.tokens) {
            if (t == m_queryClean) return 10;
            if (t.startsWith(m_queryClean)) return 11;
            if (t.contains(m_queryClean)) return 20;
        }

        return 999;
    }

    EmojiModel *m_source;
    QString m_queryClean;
};

class Sys : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool haveKdotool MEMBER m_haveKdotool CONSTANT)
    Q_PROPERTY(bool haveWlCopy MEMBER m_haveWlCopy CONSTANT)
    Q_PROPERTY(bool haveYdotool MEMBER m_haveYdotool CONSTANT)
    Q_PROPERTY(bool isSingleShot MEMBER m_isSingleShot CONSTANT)
    Q_PROPERTY(bool isDaemonOnly MEMBER m_isDaemonOnly CONSTANT)

public:
    explicit Sys(bool singleShot = false, bool daemonOnly = false, QObject *parent = nullptr)
        : QObject(parent), m_isSingleShot(singleShot), m_isDaemonOnly(daemonOnly) {
        m_haveKdotool = !QStandardPaths::findExecutable(QStringLiteral("kdotool")).isEmpty();
        m_haveWlCopy = !QStandardPaths::findExecutable(QStringLiteral("wl-copy")).isEmpty();
        m_haveYdotool = !QStandardPaths::findExecutable(QStringLiteral("ydotool")).isEmpty();
    }

    static QString getActiveWindowFast() {
        static const bool haveKdotool = !QStandardPaths::findExecutable(QStringLiteral("kdotool")).isEmpty();
        if (!haveKdotool) return {};
        QProcess p;
        p.start(QStringLiteral("kdotool"), {QStringLiteral("getactivewindow")});
        if (p.waitForFinished(80)) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return {};
    }

    Q_INVOKABLE QString cacheListPath() const {
        return QDir::homePath() + QStringLiteral("/.cache/emoji-picker/emoji.list");
    }

    Q_INVOKABLE void capturePrevWindowAsync() {
        if (!m_haveKdotool) return;
        QThreadPool::globalInstance()->start([this]() {
            const QString winId = getActiveWindowFast();
            QMetaObject::invokeMethod(this, [this, winId]() {
                m_prevWinId = winId;
            }, Qt::QueuedConnection);
        });
    }

    Q_INVOKABLE void copyToClipboard(const QString &text) const {
        if (!m_haveWlCopy || text.isEmpty()) return;
        QProcess p;
        p.start(QStringLiteral("wl-copy"));
        p.write(text.toUtf8());
        p.closeWriteChannel();
        p.waitForFinished(100);
    }

    Q_INVOKABLE void activateWindow(const QString &winId) const {
        if (m_haveKdotool && !winId.isEmpty()) {
            QProcess p;
            p.start(QStringLiteral("kdotool"), {QStringLiteral("windowactivate"), winId});
            p.waitForFinished(100);
        }
    }

    Q_INVOKABLE void simulatePaste() const {
        if (m_haveYdotool) {
            QProcess::startDetached(QStringLiteral("ydotool"),
                                    {QStringLiteral("key"), QStringLiteral("29:1"), QStringLiteral("47:1"),
                                     QStringLiteral("47:0"), QStringLiteral("29:0")});
        }
    }

    Q_INVOKABLE void pasteQueue(const QString &text) const {
        copyToClipboard(text);
        activateWindow(m_prevWinId);
        simulatePaste();
    }

    Q_INVOKABLE QString popLastGrapheme(const QString &s) const {
        if (s.isEmpty()) return s;
        QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, s);
        bf.toEnd();
        const int start = bf.toPreviousBoundary();
        return (start <= 0) ? QString() : s.left(start);
    }

    Q_INVOKABLE void positionOnActiveScreen(QQuickWindow *win) const {
        if (!win) return;
        QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
        if (screen) {
            win->setScreen(screen);
        }
    }

signals:
    void toggleRequested();
    void showRequested();
    void hideRequested();

private:
    bool m_haveKdotool;
    bool m_haveWlCopy;
    bool m_haveYdotool;
    bool m_isSingleShot;
    bool m_isDaemonOnly;
    QString m_prevWinId;
};

static QString getSocketPath() {
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) {
        runtimeDir = QDir::tempPath();
    }
    return QDir(runtimeDir).filePath(QStringLiteral("emoji-picker.sock"));
}

int main(int argc, char *argv[]) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Fast native emoji picker for KDE Plasma"));
    parser.addHelpOption();

    QCommandLineOption toggleOption(QStringLiteral("toggle"), QStringLiteral("Toggle picker visibility (default)"));
    QCommandLineOption showOption(QStringLiteral("show"), QStringLiteral("Show picker window"));
    QCommandLineOption hideOption(QStringLiteral("hide"), QStringLiteral("Hide picker window"));
    QCommandLineOption daemonOption({QStringLiteral("d"), QStringLiteral("daemon")}, QStringLiteral("Start as background daemon (hidden)"));
    QCommandLineOption quitOption({QStringLiteral("q"), QStringLiteral("quit")}, QStringLiteral("Quit running daemon"));
    QCommandLineOption onceOption(QStringLiteral("once"), QStringLiteral("Run standalone without background daemon"));

    parser.addOption(toggleOption);
    parser.addOption(showOption);
    parser.addOption(hideOption);
    parser.addOption(daemonOption);
    parser.addOption(quitOption);
    parser.addOption(onceOption);

    // Initial parsing with raw arguments before full QGuiApplication creation
    QStringList args;
    args.reserve(argc);
    for (int i = 0; i < argc; ++i) {
        args.append(QString::fromUtf8(argv[i]));
    }
    parser.parse(args);

    if (parser.isSet(QStringLiteral("help"))) {
        parser.showHelp(0);
    }

    const bool wantQuit = parser.isSet(quitOption);
    const bool wantHide = parser.isSet(hideOption);
    const bool wantShow = parser.isSet(showOption);
    const bool wantDaemon = parser.isSet(daemonOption);
    const bool wantOnce = parser.isSet(onceOption);
    const bool wantToggle = parser.isSet(toggleOption) || (!wantQuit && !wantHide && !wantShow && !wantDaemon && !wantOnce);

    const QString socketPath = getSocketPath();

    if (!wantOnce) {
        QLocalSocket clientSocket;
        clientSocket.connectToServer(socketPath);
        if (clientSocket.waitForConnected(30)) {
            if (wantQuit) {
                clientSocket.write("QUIT\n");
            } else if (wantHide) {
                clientSocket.write("HIDE\n");
            } else if (wantShow) {
                clientSocket.write("SHOW\n");
            } else if (wantToggle) {
                clientSocket.write("TOGGLE\n");
            }
            clientSocket.flush();
            clientSocket.waitForBytesWritten(100);
            return 0;
        }
    }

    if (wantQuit || wantHide) {
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("emoji-picker"));
    app.setQuitOnLastWindowClosed(false);

    QLocalServer server;
    if (!wantOnce) {
        QLocalServer::removeServer(socketPath);
        server.listen(socketPath);
    }

    Sys sys(wantOnce, wantDaemon);

    if (!wantOnce) {
        QObject::connect(&server, &QLocalServer::newConnection, [&server, &sys, &app]() {
            while (server.hasPendingConnections()) {
                QLocalSocket *sock = server.nextPendingConnection();
                QObject::connect(sock, &QLocalSocket::disconnected, sock, &QLocalSocket::deleteLater);
                QObject::connect(sock, &QLocalSocket::readyRead, [sock, &sys, &app]() {
                    while (sock->canReadLine()) {
                        const QString line = QString::fromUtf8(sock->readLine()).trimmed();
                        if (line == QLatin1String("QUIT")) {
                            app.quit();
                        } else if (line == QLatin1String("HIDE")) {
                            emit sys.hideRequested();
                        } else if (line == QLatin1String("SHOW")) {
                            emit sys.showRequested();
                        } else if (line == QLatin1String("TOGGLE")) {
                            emit sys.toggleRequested();
                        }
                    }
                });
            }
        });

        QObject::connect(&app, &QCoreApplication::aboutToQuit, [&socketPath]() {
            QLocalServer::removeServer(socketPath);
        });
    }

    EmojiModel sourceModel;
    FilterModel filterModel(&sourceModel);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Sys"), &sys);
    engine.rootContext()->setContextProperty(QStringLiteral("EmojiModel"), &filterModel);

    sourceModel.loadAsync(sys.cacheListPath());

    engine.loadFromModule("EmojiPicker", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    return app.exec();
}

#include "main.moc"
