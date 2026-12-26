// Integrated browser, like Python's webview.py. A separate executable so Qt never shares a process
// with SDL's event loop or the app's static C++ runtime, and Chromium crashes stay out of the app.
//
// The config comes as one JSON line on stdin, events go out as JSON lines on stdout (see
// webview/webview.h). It quits when stdin closes, so it doesn't outlive the app, unless told to
// detach first.

#include <QApplication>
#include <QAuthenticator>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEngineContextMenuRequest>
#include <QWebEngineCookieStore>
#include <QWebEngineDownloadRequest>
#include <QWebEngineHistory>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <memory>

// Its own copy of stdout, fd 1 points to stderr so Chromium's processes can't keep the pipe open
static int webview_out_fd = -1;
static int webview_in_fd = -1;

static void webview_emit(const QJsonObject& event) {
    if(webview_out_fd < 0) return;
    const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    const char* data = line.constData();
    size_t size = (size_t)line.size();
    while(size > 0) {
        const ssize_t written = write(webview_out_fd, data, size);
        if(written < 0) {
            if(errno == EINTR) continue;
            return;
        }
        data += written;
        size -= (size_t)written;
    }
}

static void webview_take_std_fds() {
    webview_out_fd = fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 3);
    dup2(STDERR_FILENO, STDOUT_FILENO);
    webview_in_fd = fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3);
    const int null = open("/dev/null", O_RDONLY | O_CLOEXEC);
    dup2(null, STDIN_FILENO);
    close(null);
}

// Byte by byte so nothing after the first line is taken from the notifier reading the rest
static bool webview_read_line(QByteArray& line) {
    char c;
    while(true) {
        const ssize_t got = read(webview_in_fd, &c, 1);
        if(got < 0 && errno == EINTR) continue;
        if(got <= 0) return false;
        if(c == '\n') return true;
        line.append(c);
    }
}

// Like Python's config_qt_flags(), Linux had issues with blank login pages and broken contexts,
// software mode helped out
static void webview_qt_flags(bool debug, bool software) {
    QByteArray flags = "--no-sandbox";
    if(software) flags += " --disable-gpu";
    flags += debug ? " --enable-logging --log-level=0" : " --disable-logging";
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
    if(software) qputenv("QMLSCENE_DEVICE", "softwarecontext");
}

static void webview_proxy(const QJsonObject& config) {
    if(config.isEmpty()) return;
    const QString type = config["type"].toString();
    QNetworkProxy proxy;
    if(type == "socks5") {
        proxy.setType(QNetworkProxy::Socks5Proxy);
    } else if(type == "http") {
        proxy.setType(QNetworkProxy::HttpProxy);
    } else {
        std::fprintf(stderr, "%s proxy is not supported by Qt\n", qPrintable(type));
        return;
    }
    proxy.setHostName(config["host"].toString());
    proxy.setPort((quint16)config["port"].toInt());
    if(!config["username"].toString().isEmpty()) proxy.setUser(config["username"].toString());
    if(!config["password"].toString().isEmpty()) proxy.setPassword(config["password"].toString());
    QNetworkProxy::setApplicationProxy(proxy);
}

// Forwards the integrated extension's requests to the RPC server, the page can't reach it itself
class WebviewRpcProxy : public QObject {
    Q_OBJECT

public:
    WebviewRpcProxy(const QString& rpc_url, QObject* parent)
        : QObject(parent)
        , rpc_url(rpc_url) {
    }

    Q_INVOKABLE QVariantMap
        handle(const QVariant& method, const QVariant& path, const QVariant& body) {
        // JavaScript's null comes as std::nullptr_t, which QVariant::isNull() doesn't count
        const bool string = body.typeId() == QMetaType::QString;
        if(!string && body.isValid() && !body.isNull() && body.typeId() != QMetaType::Nullptr) {
            return {};
        }
        QNetworkRequest request(QUrl(rpc_url + path.toString()));
        QByteArray data;
        if(string) {
            data = body.toString().toUtf8();
            // What fetch() sends with a string body, Qt warns and guesses a form otherwise
            request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain;charset=UTF-8");
        }
        QNetworkReply* reply = network.sendCustomRequest(request, method.toString().toUtf8(), data);
        // The page waits on the result of the call, like Python's blocking wait
        QEventLoop loop;
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        reply->deleteLater();
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if(!status.isValid()) return {};
        return {
            {"status", status.toInt()},
            {"body", QString::fromLatin1(reply->readAll().toBase64())},
        };
    }

private:
    QString rpc_url;
    QNetworkAccessManager network;
};

struct Webview {
    QWidget* window;
    QWebEngineProfile* profile;
    QWebEngineView* view;
    QWebEnginePage* page;
    QString extension;
};

static const QString webview_icon_back = QString::fromUcs4(U"\U000F004D");
static const QString webview_icon_forward = QString::fromUcs4(U"\U000F0054");
static const QString webview_icon_reload = QString::fromUcs4(U"\U000F0450");
static const QString webview_icon_stop = QString::fromUcs4(U"\U000F0156");

static QString webview_style(const QJsonObject& style, const QString& icon_font) {
    const QString bg = style["bg"].toString();
    const QString accent = style["accent"].toString();
    const QString text = style["text"].toString();
    const QString text_dim = style["text_dim"].toString();
    const QString radius = QString::number(style["corner_radius"].toInt()) + "px";
    return QString(R"(
        #controls * {
            background: %1;
            color: %3;
            font-size: 14pt;
            border-radius: 0px;
            border: 0px;
            margin: 0px;
            padding: 0px;
        }
        #controls QProgressBar::chunk {
            background: %2;
        }
        #controls QPushButton {
            font-family: '%6';
            padding: 5px;
            padding-bottom: 3px;
        }
        #controls QPushButton:disabled {
            color: %4;
        }
        #controls QLineEdit {
            font-size: 12px;
            padding: 5px;
            padding-bottom: 3px;
        }
        QMenu {
            padding: 5px;
            background-color: %1;
        }
        QMenu::item {
            margin: 1px;
            padding: 2px 7px 2px 7px;
            border-radius: %5;
            color: %3;
        }
        QMenu::item:disabled {
            color: %4;
        }
        QMenu::item:selected:enabled {
            background-color: %2;
        }
        QMenu::icon {
            padding-left: 7px;
        }
    )")
        .arg(bg, accent, text, text_dim, radius, icon_font);
}

static void webview_add_game(Webview& w, const QString& url) {
    const QString arg = QString::fromUtf8(
        QJsonDocument(QJsonArray{url}).toJson(QJsonDocument::Compact));
    // [url] -> url, quoted and escaped for JavaScript by the JSON encoding
    w.page->runJavaScript("addGame(" + arg.mid(1, arg.size() - 2) + ");");
}

static Webview webview_create(QApplication& app, const QJsonObject& config) {
    Webview w = {};
    const bool private_profile = config["private"].toBool();
    const bool buttons = config["buttons"].toBool();
    const bool extension = config["extension"].toBool();

    const QStringList families = QFontDatabase::applicationFontFamilies(
        QFontDatabase::addApplicationFont(":/webview/icons.ttf"));
    const QString icon_font = families.isEmpty() ? QString() : families.first();
    const QIcon icon(":/webview/icon.png");

    w.window = new QWidget();
    w.window->setWindowIcon(icon);
    const QJsonArray size = config["size"].toArray();
    if(size.size() == 2) w.window->resize(size[0].toInt(), size[1].toInt());
    const QJsonArray pos = config["pos"].toArray();
    if(pos.size() == 2) w.window->move(pos[0].toInt(), pos[1].toInt());
    auto* layout = new QVBoxLayout(w.window);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* controls = new QWidget(w.window);
    controls->setObjectName("controls");
    auto* controls_layout = new QVBoxLayout(controls);
    controls_layout->setContentsMargins(0, 0, 0, 0);
    controls_layout->setSpacing(0);
    auto* bar = new QWidget(controls);
    auto* bar_layout = new QHBoxLayout(bar);
    bar_layout->setContentsMargins(0, 0, 0, 0);
    bar_layout->setSpacing(0);
    auto* back = new QPushButton(webview_icon_back, bar);
    auto* forward = new QPushButton(webview_icon_forward, bar);
    auto* reload = new QPushButton(webview_icon_reload, bar);
    auto* url_edit = new QLineEdit(bar);
    auto* add = new QPushButton(icon, "", bar);
    bar_layout->addWidget(back);
    bar_layout->addWidget(forward);
    bar_layout->addWidget(reload);
    bar_layout->addWidget(url_edit);
    bar_layout->addWidget(add);
    if(buttons) {
        controls_layout->addWidget(bar);
    } else {
        bar->setVisible(false);
    }
    auto* progress = new QProgressBar(controls);
    progress->setTextVisible(false);
    progress->setFixedHeight(2);
    progress->setMaximum(100);
    controls_layout->addWidget(progress);

    // Named like Python's, whose frozen builds are also called F95Checker, so logins are kept
    w.profile = private_profile ? new QWebEngineProfile() : new QWebEngineProfile("F95Checker");
    w.view = new QWebEngineView(w.profile, w.window);
    w.page = w.view->page();
    const QJsonObject proxy = config["proxy"].toObject();
    if(!proxy["username"].toString().isEmpty()) {
        const QString user = proxy["username"].toString();
        const QString password = proxy["password"].toString();
        QObject::connect(
            w.page,
            &QWebEnginePage::proxyAuthenticationRequired,
            [user, password](const QUrl&, QAuthenticator* auth, const QString&) {
                auth->setUser(user);
                auth->setPassword(password);
            });
    }

    QWebEngineSettings* settings = w.page->settings();
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    settings->setAttribute(QWebEngineSettings::ScrollAnimatorEnabled, true);
    app.setWheelScrollLines(app.wheelScrollLines() * 2);

    const QString title = config["title"].toString();
    if(!title.isEmpty()) {
        w.window->setWindowTitle(title);
    } else {
        QObject::connect(w.view, &QWebEngineView::titleChanged, w.window, &QWidget::setWindowTitle);
    }

    if(extension) {
        QFile channel_js(":/qtwebchannel/qwebchannel.js");
        QFile extension_js(":/webview/integrated.js");
        // Both built in, can't fail
        (void)channel_js.open(QIODevice::ReadOnly);
        (void)extension_js.open(QIODevice::ReadOnly);
        w.extension = QString::fromUtf8(channel_js.readAll() + extension_js.readAll());
        auto* channel = new QWebChannel(w.page);
        channel->registerObject(
            "rpcproxy",
            new WebviewRpcProxy(config["rpc_url"].toString(), channel));
        w.page->setWebChannel(channel);
        w.view->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(
            w.view,
            &QWidget::customContextMenuRequested,
            [w, icon](const QPoint& pos) mutable {
                QMenu* menu = w.view->createStandardContextMenu();
                menu->setAttribute(Qt::WA_DeleteOnClose);
                const QString link = w.view->lastContextMenuRequest()->linkUrl().toString();
                const QString page_url = w.view->url().toString();
                if(!link.isEmpty()) {
                    if(link.contains("f95zone.to/threads/")) {
                        QAction* action = menu->addAction(icon, "Add this link to F95Checker");
                        QObject::connect(action, &QAction::triggered, [w, link]() mutable {
                            webview_add_game(w, link);
                        });
                    }
                } else if(page_url.contains("f95zone.to/threads/")) {
                    QAction* action = menu->addAction(icon, "Add this page to F95Checker");
                    QObject::connect(action, &QAction::triggered, [w, page_url]() mutable {
                        webview_add_game(w, page_url);
                    });
                }
                menu->popup(w.view->mapToGlobal(pos));
            });
        QObject::connect(add, &QPushButton::clicked, [w]() mutable {
            webview_add_game(w, w.view->url().toString());
        });
    } else {
        add->setVisible(false);
    }

    auto loading = std::make_shared<bool>(false);
    auto update_history = [w, back, forward]() {
        back->setEnabled(w.view->history()->canGoBack());
        forward->setEnabled(w.view->history()->canGoForward());
    };
    auto load_started = [=]() {
        *loading = true;
        update_history();
        reload->setText(webview_icon_stop);
        progress->setValue(1);
    };
    auto load_finished = [=]() {
        *loading = false;
        update_history();
        reload->setText(webview_icon_reload);
        progress->setValue(0);
        // Every page, the extension is plain JavaScript and isn't injected otherwise
        if(!w.extension.isEmpty()) w.page->runJavaScript(w.extension);
    };
    QObject::connect(w.view, &QWebEngineView::loadStarted, load_started);
    QObject::connect(w.view, &QWebEngineView::loadProgress, [=](int value) {
        update_history();
        reload->setText(webview_icon_stop);
        progress->setValue(std::max(1, value));
    });
    QObject::connect(w.view, &QWebEngineView::loadFinished, load_finished);
    QObject::connect(reload, &QPushButton::clicked, [=]() {
        if(*loading) {
            w.view->stop();
            load_finished();
        } else {
            w.view->reload();
            load_started();
        }
    });
    QObject::connect(back, &QPushButton::clicked, w.view, &QWebEngineView::back);
    QObject::connect(forward, &QPushButton::clicked, w.view, &QWebEngineView::forward);
    QObject::connect(w.view, &QWebEngineView::urlChanged, [url_edit](const QUrl& url) {
        url_edit->setText(url.toString());
        url_edit->setCursorPosition(0);
    });
    QObject::connect(url_edit, &QLineEdit::returnPressed, [w, url_edit]() {
        w.view->setUrl(QUrl(url_edit->text()));
    });

    QObject::connect(
        w.profile,
        &QWebEngineProfile::downloadRequested,
        [w](QWebEngineDownloadRequest* download) {
            const QString old_path = download->downloadDirectory() + "/" +
                                     download->downloadFileName();
            const QString suffix = QFileInfo(old_path).suffix();
            const QString path = QFileDialog::getSaveFileName(
                w.view,
                "Save File",
                old_path,
                suffix.isEmpty() ? QString() : "*." + suffix);
            if(path.isEmpty()) return;
            const QFileInfo info(path);
            download->setDownloadDirectory(info.absolutePath());
            download->setDownloadFileName(info.fileName());
            download->accept();
        });
    QObject::connect(
        w.page,
        &QWebEnginePage::newWindowRequested,
        [w](QWebEngineNewWindowRequest& request) { w.view->setUrl(request.requestedUrl()); });

    const QJsonObject style = config["style"].toObject();
    w.window->setStyleSheet(webview_style(style, icon_font));
    w.page->setBackgroundColor(QColor(style["bg"].toString()));

    layout->addWidget(controls, 0);
    layout->addWidget(w.view, 1);
    return w;
}

static void webview_set_cookies(Webview& w, const QJsonObject& cookies) {
    const QUrl origin(cookies["url"].toString());
    const QJsonObject values = cookies["values"].toObject();
    for(auto it = values.begin(); it != values.end(); it++) {
        w.profile->cookieStore()->setCookie(
            QNetworkCookie(it.key().toUtf8(), it.value().toString().toUtf8()),
            origin);
    }
}

static void webview_action_cookies(Webview& w, const QJsonObject& config) {
    QObject::connect(
        w.profile->cookieStore(),
        &QWebEngineCookieStore::cookieAdded,
        [](const QNetworkCookie& cookie) {
            webview_emit({
                {"event", "cookie"},
                {"name", QString::fromUtf8(cookie.name())},
                {"value", QString::fromUtf8(cookie.value())},
            });
        });
    const QString title_search = config["title_search"].toString();
    if(!title_search.isEmpty()) {
        QObject::connect(
            w.view,
            &QWebEngineView::titleChanged,
            [w, title_search](const QString& title) {
                if(!title.contains(title_search)) return;
                webview_emit({{"event", "title_found"}});
                w.window->close();
            });
    }
    w.window->setWindowFlag(Qt::WindowStaysOnTopHint, true);
}

// Clicks the element until the page leaves the original host, like Python's xpath_css_redirect()
static void webview_action_redirect(Webview& w, const QJsonObject& config, const QUrl& url) {
    QString xpath = config["xpath"].toString();
    const QString css = config["css"].toString();
    int32_t xpath_index = 0;
    const QRegularExpressionMatch index_match = QRegularExpression(R"(\[(\d+)\]$)").match(xpath);
    if(index_match.hasMatch()) {
        xpath_index = index_match.captured(1).toInt() - 1;
        xpath.truncate(index_match.capturedStart());
    }
    const auto js_string = [](const QString& s) {
        const QString arg = QString::fromUtf8(
            QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact));
        return arg.mid(1, arg.size() - 2);
    };
    QString script;
    if(!xpath.isEmpty()) {
        script += QString(R"(
            redirectClickElements = document.evaluate(%1, document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);
            if (redirectClickElements) {
                redirectClickElement = redirectClickElements.snapshotItem(%2);
                if (redirectClickElement) {
                    redirectClickElement.click();
                }
            }
        )")
                      .arg(js_string(xpath))
                      .arg(xpath_index);
    }
    if(!css.isEmpty()) {
        script += QString(R"(
            redirectClickElement = document.querySelector(%1);
            if (redirectClickElement) {
                redirectClickElement.click();
            }
        )")
                      .arg(js_string(css));
    }
    QMetaObject::Connection clicker;
    if(!script.isEmpty()) {
        clicker = QObject::connect(w.view, &QWebEngineView::loadProgress, [w, script](int) {
            w.page->runJavaScript(script);
        });
    }
    auto clicking = std::make_shared<QMetaObject::Connection>(clicker);
    QObject::connect(w.view, &QWebEngineView::urlChanged, [url, clicking](const QUrl& changed) {
        if(changed.host() == url.host()) return;
        webview_emit({{"event", "redirect"}, {"url", changed.toString()}});
        QObject::disconnect(*clicking);
    });
    w.window->setWindowFlag(Qt::WindowStaysOnTopHint, true);
}

int main(int argc, char** argv) {
    webview_take_std_fds();
    QByteArray line;
    if(!webview_read_line(line)) {
        std::fprintf(stderr, "No config on stdin\n");
        return 1;
    }
    QJsonParseError error;
    const QJsonObject config = QJsonDocument::fromJson(line, &error).object();
    if(error.error != QJsonParseError::NoError) {
        std::fprintf(stderr, "Invalid config: %s\n", qPrintable(error.errorString()));
        return 1;
    }
    const QString action = config["action"].toString();

    webview_qt_flags(config["debug"].toBool(), config["software"].toBool());
    webview_proxy(config["proxy"].toObject());
    QApplication::setApplicationName("F95Checker");
    QApplication app(argc, argv);

    // Quits with the app, a detached one stays open
    bool detached = false;
    QByteArray input;
    QSocketNotifier notifier(webview_in_fd, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, [&]() {
        char buf[256];
        const ssize_t got = read(webview_in_fd, buf, sizeof(buf));
        if(got < 0 && errno == EINTR) return;
        if(got <= 0) {
            notifier.setEnabled(false);
            if(!detached) app.quit();
            return;
        }
        input.append(buf, got);
        qsizetype end;
        while((end = input.indexOf('\n')) >= 0) {
            const QJsonObject message = QJsonDocument::fromJson(input.left(end)).object();
            input.remove(0, end + 1);
            // Nothing is listening anymore, the end of stdout tells the app it's done with us
            if(message["detach"].toBool() && !detached) {
                detached = true;
                close(webview_out_fd);
                webview_out_fd = -1;
            }
        }
    });

    if(action == "user_agent") {
        // Only the profile is needed, Python's window was never shown either
        QWebEngineProfile profile;
        webview_emit({{"event", "user_agent"}, {"value", profile.httpUserAgent()}});
        return 0;
    }

    Webview w = webview_create(app, config);
    const QUrl url(config["url"].toString());
    webview_set_cookies(w, config["cookies"].toObject());
    if(action == "cookies") {
        webview_action_cookies(w, config);
    } else if(action == "redirect") {
        webview_action_redirect(w, config, url);
    } else if(action != "open") {
        std::fprintf(stderr, "Unknown action %s\n", qPrintable(action));
        return 1;
    }
    w.view->setUrl(url);
    w.window->show();
    const int ret = app.exec();
    // The page before its profile, Qt warns about the profile being released first otherwise
    delete w.window;
    delete w.profile;
    return ret;
}

#include "webview.moc"
