// ETAPDF - PDF Reader for Interactive Whiteboards
// Developer: Erdem Uygun
// Developed with AI assistance.
// SPDX-License-Identifier: GPL-3.0-only

#include <cstdio>
#include <sys/stat.h>
#include <QProcess>
#include <QFileInfo>
#include <atomic>

#include <QtWidgets>
#include <QtConcurrent>
#include <poppler-qt6.h>
#include <algorithm>
#include <cmath>
#include <memory>

using PDF = std::shared_ptr<Poppler::Document>;


struct SearchHit {
    int page;
    QRectF rect;
};

struct SearchResult {
    QVector<SearchHit> hits;
    QString error;
};

struct Result {
    int rotation = 0;
    QSizeF originalSize;
    double scale = 1.0;

    PDF doc;
    QImage image;
    QString error;
    int count = 0;
    int resumePage = 0;
};

class Reader : public QWidget {
    QScrollArea *area;

    QLabel *canvas;
    QWidget *searchBar;
    QLineEdit *searchInput;
    QLabel *searchCount;
    QPushButton *searchButton;
    QPushButton *searchPrev;
    QPushButton *searchNext;
    QPushButton *findButton;
    QVector<SearchHit> hits;
    int hitIndex = -1;
    bool focusHit = false;
    std::shared_ptr<std::atomic_bool> cancelSearch;
    quint64 searchGeneration = 0;

    QPushButton *counter;
    QLabel *status;
    QPushButton *full;
    QPushButton *widthButton;
    QPushButton *lockButton;
    QStackedWidget *stack;
    bool widthMode = false;
    QPushButton *prev;
    QPushButton *next;
    QPushButton *plus;
    QPushButton *minus;
    QPushButton *fit;
    QFutureWatcher<Result> watcher;
    QTimer timer;
    PDF document;
    QString path;
    int page = 0;
    int pages = 0;
    double zoom = 1.0;
    bool busy = false;
    bool pending = false;
    bool centered = true;
    int documentRotation = 0;
    QHash<int,int> pageRotations;
    QPushButton *rotateButton = nullptr;
    quint64 generation = 0;
    quint64 active = 0;

    QSettings positions{QSettings::IniFormat, QSettings::UserScope,
                        "ETAPDF", "pages"};
    QString positionKey;

    void setDocumentPath(const QString &file) {
        path = file;
        const auto name = QFileInfo(file).absoluteFilePath().toUtf8();
        positionKey = QString::fromLatin1(
            QCryptographicHash::hash(name,QCryptographicHash::Sha256).toHex());
    }

    bool askToResume(int number) {
        QDialog dialog(this);
        dialog.setWindowTitle("Kaldığın yerden devam et");
        auto layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(24,24,24,24);
        layout->setSpacing(20);
        auto title = new QLabel(&dialog);
        title->setTextFormat(Qt::PlainText);
        title->setText(title->fontMetrics().elidedText(
            QFileInfo(path).fileName(),Qt::ElideMiddle,490));
        title->setAlignment(Qt::AlignCenter);
        layout->addWidget(title);
        auto question = new QLabel(
            QString("En son %1. sayfada kaldınız.\nNereden başlamak istersiniz?").arg(number));
        question->setAlignment(Qt::AlignCenter);
        question->setStyleSheet("font-size:21px; font-weight:600;");
        layout->addWidget(question);
        auto buttons = new QHBoxLayout;
        auto start = new QPushButton("Baştan Başla");
        auto resume = new QPushButton("Kaldığın Yerden Devam Et");
        start->setMinimumWidth(175);
        resume->setMinimumWidth(295);
        resume->setObjectName("full");
        resume->setDefault(true);
        buttons->addWidget(start);
        buttons->addWidget(resume);
        layout->addLayout(buttons);
        connect(start,&QPushButton::clicked,&dialog,&QDialog::reject);
        connect(resume,&QPushButton::clicked,&dialog,&QDialog::accept);
        return dialog.exec()==QDialog::Accepted;
    }

    void controls() {
        if (rotateButton)
            rotateButton->setEnabled(pages > 0);
        searchButton->setEnabled(pages > 0);
        counter->setEnabled(pages > 0);
        widthButton->setEnabled(pages > 0);
        lockButton->setEnabled(pages > 0);
        prev->setEnabled(page > 0);
        next->setEnabled(page + 1 < pages);
        plus->setEnabled(pages > 0 && zoom < 5.0);
        minus->setEnabled(pages > 0 && zoom > 0.5);
        fit->setEnabled(pages > 0);
        counter->setText(pages ? QString("%1 / %2").arg(page+1).arg(pages) : "— / —");
    }

    void request() {
        if (path.isEmpty()) return;
        ++generation;
        pending = true;
        timer.start(70);
        controls();
    }

    void render() {
        if (busy || !pending) return;
        busy = true;
        pending = false;
        active = generation;
        status->setText(dock==2 ? "Yükleniyor…" : "…");

        auto doc = document;
        auto file = path;
        int index = page;
        const int saved = doc ? 0 : positions.value(positionKey,0).toInt();
        double factor = zoom;
        bool useWidth = widthMode;
        int rotation = (documentRotation +
                        pageRotations.value(page,0)) % 4;
        QSize size = area->maximumViewportSize();

        watcher.setFuture(QtConcurrent::run(
            [doc,file,index,factor,size,useWidth,rotation,saved]() mutable {
                Result r;
                if (!doc) {
                    doc = PDF(Poppler::Document::load(file));
                    if (!doc || doc->isLocked()) {
                        r.error = "PDF açılamadı veya parola korumalı.";
                        return r;
                    }
                    doc->setRenderHint(Poppler::Document::Antialiasing,true);
                    doc->setRenderHint(Poppler::Document::TextAntialiasing,true);
                }

                r.doc = doc;
                r.count = doc->numPages();
                // Ask only after validating the PDF, before rendering either page.
                if (saved > 1 && saved <= r.count) {
                    r.resumePage = saved;
                    return r;
                }
                auto current = doc->page(index);
                if (!current) {
                    r.error = "Sayfa açılamadı.";
                    return r;
                }

                auto s = current->pageSizeF();
                r.originalSize = s;
                r.rotation = rotation;
                if (rotation % 2)
                    s.transpose();
                if (s.isEmpty()) {
                    r.error = "Geçersiz sayfa boyutu.";
                    return r;
                }


                double horizontal =
                    std::max(1,size.width()-32)/s.width();
                double vertical =
                    std::max(1,size.height()-32)/s.height();

                double scale = (useWidth ? horizontal :
                    std::min(horizontal,vertical))*factor;

                scale = std::min(scale,
                    std::sqrt(10000000.0/(s.width()*s.height())));

                scale = std::min(scale,
                    8192.0/std::max(s.width(),s.height()));

                if (!std::isfinite(scale) || scale <= 0) {
                    r.error = "Geçersiz görüntü ölçeği.";
                    return r;
                }

                r.scale = scale;
                r.image = current->renderToImage(
                    72*scale,72*scale,
                    -1,-1,-1,-1,
                    static_cast<Poppler::Page::Rotation>(rotation));
                if (r.image.isNull())
                    r.error = "Görüntü oluşturulamadı.";
                return r;
            }
        ));
    }

    void finished() {
        busy = false;
        auto r = watcher.result();

        if (active == generation) {
            document = r.doc;
            if (r.resumePage) {
                // Prevent resize events in the modal loop from starting a render.
                busy = true;
                page = askToResume(r.resumePage) ? r.resumePage-1 : 0;
                busy = false;
                pages = r.count;
                request();
                return;
            }
            pages = r.count;
            controls();

            if (!r.error.isEmpty()) {
                status->setText("Hata");
                canvas->clear();
                canvas->setText(r.error);
                canvas->adjustSize();
            } else {
                auto h = area->horizontalScrollBar();
                auto v = area->verticalScrollBar();

                double x = (h->value()+h->pageStep()/2.0)/
                    std::max(1,h->maximum()+h->pageStep());
                double y = (v->value()+v->pageStep()/2.0)/
                    std::max(1,v->maximum()+v->pageStep());


                QRectF selectedRect;

                if (hitIndex >= 0 && hitIndex < hits.size()
                    && hits[hitIndex].page == page) {
                    QPainter painter(&r.image);
                    painter.setRenderHint(QPainter::Antialiasing);

                    auto rect = hits[hitIndex].rect;
                    const double w = r.originalSize.width();
                    const double h = r.originalSize.height();

                    switch (r.rotation) {
                    case 1:
                        rect = QRectF(h-rect.bottom(),rect.left(),
                                      rect.height(),rect.width());
                        break;
                    case 2:
                        rect = QRectF(w-rect.right(),h-rect.bottom(),
                                      rect.width(),rect.height());
                        break;
                    case 3:
                        rect = QRectF(rect.top(),w-rect.right(),
                                      rect.height(),rect.width());
                        break;
                    }

                    selectedRect = QRectF(
                        rect.x()*r.scale,
                        rect.y()*r.scale,
                        rect.width()*r.scale,
                        rect.height()*r.scale
                    ).adjusted(-3,-3,3,3);

                    painter.setBrush(QColor(255,220,0,110));
                    painter.setPen(QPen(QColor(125,75,0),2));
                    painter.drawRoundedRect(selectedRect,3,3);
                }

                canvas->setPixmap(QPixmap::fromImage(r.image));
                canvas->resize(r.image.size());
                // Only remember a page that was actually displayed.
                if (page == 0) {
                    if (positions.contains(positionKey))
                        positions.remove(positionKey);
                } else if (positions.value(positionKey).toInt() != page+1) {
                    positions.setValue(positionKey,page+1);
                }

                if (centered) {
                    h->setValue(h->maximum()/2);
                    v->setValue(0);
                } else {
                    h->setValue(qRound(x*canvas->width()-h->pageStep()/2.0));
                    v->setValue(qRound(y*canvas->height()-v->pageStep()/2.0));
                }


                if (focusHit && !selectedRect.isEmpty()) {
                    area->ensureVisible(
                        qRound(selectedRect.center().x()),
                        qRound(selectedRect.center().y()),
                        area->viewport()->width()/3,
                        area->viewport()->height()/3);
                    focusHit = false;
                }

                centered = false;
                status->setText(QString("%1%").arg(qRound(zoom*100)));
            }
        }
        if (pending) timer.start(1);
    }

    void turn(int delta) {
        int target = page + delta;
        if (target < 0 || target >= pages) return;
        page = target;
        centered = true;
        request();
    }





    void clearSearch() {
        ++searchGeneration;
        if (cancelSearch)
            cancelSearch->store(true);

        hits.clear();
        hitIndex = -1;
        focusHit = false;
        searchCount->clear();
        searchPrev->setEnabled(false);
        searchNext->setEnabled(false);
        findButton->setEnabled(true);
    }

    void closeSearch() {
        clearSearch();
        searchInput->clear();
        searchBar->hide();
        request();
    }

    void showSearch() {
        if (searchBar->isVisible()) {
            closeSearch();
            return;
        }
        searchBar->show();
        searchInput->setFocus(Qt::OtherFocusReason);
        searchInput->selectAll();
        request();
    }

    void selectHit(int index) {
        if (hits.isEmpty()) return;

        hitIndex = (index + hits.size()) % hits.size();
        page = hits[hitIndex].page;
        focusHit = true;
        centered = true;

        searchCount->setText(
            QString("%1 / %2").arg(hitIndex+1).arg(hits.size()));

        request();
    }

    void startSearch() {
        QString query = searchInput->text().trimmed();
        if (query.isEmpty() || path.isEmpty()) return;

        clearSearch();
        request();

        auto token = std::make_shared<std::atomic_bool>(false);
        cancelSearch = token;
        auto id = searchGeneration;
        auto file = path;

        searchCount->setText("Aranıyor…");
        findButton->setEnabled(false);

        auto job = new QFutureWatcher<SearchResult>(this);

        connect(job,&QFutureWatcher<SearchResult>::finished,
                this,[this,job,id] {
            job->deleteLater();

            if (id != searchGeneration) return;

            auto result = job->result();
            findButton->setEnabled(true);

            if (!result.error.isEmpty()) {
                searchCount->setText(result.error);
                return;
            }

            hits = std::move(result.hits);

            if (hits.isEmpty()) {
                searchCount->setText("Bulunamadı");
                return;
            }

            searchPrev->setEnabled(hits.size()>1);
            searchNext->setEnabled(hits.size()>1);
            selectHit(0);
        });

        job->setFuture(QtConcurrent::run(
            [file,query,token] {
                SearchResult result;
                auto pdf = Poppler::Document::load(file);

                if (!pdf || pdf->isLocked()) {
                    result.error = "PDF açılamadı";
                    return result;
                }

                for (int i=0;i<pdf->numPages();++i) {
                    if (token->load()) return result;

                    auto current = pdf->page(i);
                    if (!current) continue;

                    auto matches = current->search(
                        query, Poppler::Page::IgnoreCase);

                    for (const auto &rect : matches) {
                        if (token->load()) return result;
                        result.hits.append(SearchHit{i,rect});
                    }
                }
                return result;
            }
        ));
    }

    void createSearchBar(QVBoxLayout *root) {
        searchBar = new QFrame;
        searchBar->setObjectName("searchBar");

        searchBar->setStyleSheet(R"css(
            QFrame#searchBar {
                background:#162b44;
                border:none;
            }
            QLineEdit {
                background:white;
                color:#142337;
                border:2px solid #709ec6;
                border-radius:10px;
                min-height:52px;
                padding:0 14px;
                font-size:21px;
            }
            QLineEdit:focus {
                border:3px solid #42a5f5;
            }
            QLabel {
                background:transparent;
                color:white;
                font-size:17px;
                font-weight:600;
            }
            QPushButton {
                min-height:54px;
                min-width:48px;
                background:#304c6e;
                color:white;
                border-radius:10px;
                padding:0 12px;
                font-size:18px;
            }
            QPushButton:pressed {
                background:#527ca5;
            }
            QPushButton:disabled {
                background:#23384f;
                color:#869bb2;
            }

            QPushButton#keyboard {
                background:#08746d;
                color:white;
                font-weight:600;
            }
            QPushButton#keyboard:pressed {
                background:#05534e;
            }
            QPushButton#find {
                background:#0969bd;
            }
        )css");

        auto row = new QHBoxLayout(searchBar);
        row->setContentsMargins(14,10,14,10);
        row->setSpacing(10);

        searchInput = new QLineEdit;
        searchInput->setPlaceholderText("PDF içinde ara…");
        searchInput->setClearButtonEnabled(true);
        searchInput->setMaxLength(250);
        searchInput->setMinimumWidth(200);

        findButton = new QPushButton("Ara");
        findButton->setObjectName("find");

        searchCount = new QLabel;
        searchCount->setMinimumWidth(125);
        searchCount->setAlignment(Qt::AlignCenter);

        searchPrev = new QPushButton("❮");
        searchNext = new QPushButton("❯");
        searchPrev->setAccessibleName("Önceki sonuç");
        searchNext->setAccessibleName("Sonraki sonuç");
        searchPrev->setEnabled(false);
        searchNext->setEnabled(false);

        auto close = new QPushButton("Kapat");


        auto keyboard = new QPushButton("Klavye");
        keyboard->setObjectName("keyboard");
        keyboard->setFocusPolicy(Qt::NoFocus);
        keyboard->setAccessibleName("ETA Klavye aç");
        keyboard->setToolTip("ETA ekran klavyesini aç");
        keyboard->setCursor(Qt::PointingHandCursor);

        connect(keyboard,&QPushButton::clicked,this,[this] {
            searchInput->setFocus(Qt::OtherFocusReason);

            const QString program = "/usr/bin/eta-keyboard";

            if (!QFileInfo(program).isExecutable()) {
                QMessageBox::information(
                    this,
                    "ETAPDF",
                    "Bu cihazda ETA Klavye bulunamadı.");
                return;
            }

            if (!QProcess::startDetached(
                    program,QStringList{"show"})) {
                QMessageBox::warning(
                    this,
                    "ETAPDF",
                    "ETA Klavye başlatılamadı.");
            }
        });

        row->addWidget(searchInput,1);
        row->addWidget(keyboard);
        row->addWidget(findButton);
        row->addWidget(searchCount);
        row->addWidget(searchPrev);
        row->addWidget(searchNext);
        row->addWidget(close);

        root->insertWidget(0,searchBar);
        searchBar->hide();

        connect(findButton,&QPushButton::clicked,
                this,&Reader::startSearch);

        connect(searchInput,&QLineEdit::returnPressed,
                this,&Reader::startSearch);

        connect(searchInput,&QLineEdit::textEdited,
                this,[this] {
                    bool hadHits = !hits.isEmpty();
                    clearSearch();
                    if (hadHits) request();
                });

        connect(searchPrev,&QPushButton::clicked,
                this,[this]{selectHit(hitIndex-1);});

        connect(searchNext,&QPushButton::clicked,
                this,[this]{selectHit(hitIndex+1);});

        connect(close,&QPushButton::clicked,
                this,&Reader::closeSearch);

        auto shortcut = new QShortcut(QKeySequence::Find,this);

        connect(shortcut,&QShortcut::activated,this,[this] {
            if (pages < 1) return;
            if (!searchBar->isVisible()) showSearch();
            searchInput->setFocus();
            searchInput->selectAll();
        });
    }

    void goToPage() {
        if (pages < 1) return;

        QDialog dialog(this);
        dialog.setWindowTitle("Sayfaya Git");
        dialog.setModal(true);
        dialog.setFixedSize(390,548);

        dialog.setStyleSheet(R"css(
            QDialog {
                background:#f1f5f9;
            }
            QLabel {
                background:transparent;
                color:#172b43;
                font-size:18px;
            }
            QLabel#heading {
                font-size:25px;
                font-weight:700;
            }
            QLineEdit {
                background:white;
                color:#102943;
                border:2px solid #246ba8;
                border-radius:12px;
                font-size:33px;
                font-weight:700;
                min-height:62px;
            }
            QPushButton {
                background:white;
                border:1px solid #cbd5e1;
                border-radius:12px;
                color:#16324e;
                font-size:25px;
                font-weight:600;
                min-height:60px;
            }
            QPushButton:pressed {
                background:#bddcf9;
            }
            QPushButton#go {
                background:#0969bd;
                color:white;
            }
            QPushButton#go:disabled {
                background:#bccada;
                color:#435469;
            }
            QPushButton#go:pressed {
                background:#064984;
            }
            QPushButton#erase {
                background:#dce5ef;
                font-size:19px;
            }
            QPushButton#cancel {
                background:#dce5ef;
                font-size:18px;
                min-height:46px;
            }
        )css");

        auto layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(20,15,20,15);
        layout->setSpacing(8);

        auto heading = new QLabel("Sayfaya Git");
        heading->setObjectName("heading");
        heading->setAlignment(Qt::AlignCenter);
        layout->addWidget(heading);

        auto hint = new QLabel(
            QString("1 ile %1 arasında bir sayfa seçin").arg(pages));
        hint->setAlignment(Qt::AlignCenter);
        layout->addWidget(hint);

        auto input = new QLineEdit;
        input->setAlignment(Qt::AlignCenter);
        input->setReadOnly(true);
        input->setFocusPolicy(Qt::NoFocus);
        input->setPlaceholderText(QString::number(page+1));
        input->setMaxLength(QString::number(pages).size());
        layout->addWidget(input);

        auto grid = new QGridLayout;
        grid->setSpacing(8);
        layout->addLayout(grid);

        for (int n=0;n<=9;++n) {
            auto key = new QPushButton(QString::number(n));
            key->setAutoDefault(false);
            key->setFocusPolicy(Qt::NoFocus);

            int row = n==0 ? 3 : (n-1)/3;
            int col = n==0 ? 1 : (n-1)%3;

            grid->addWidget(key,row,col);

            connect(key,&QPushButton::clicked,&dialog,
                [input,n] {
                    if (input->text().isEmpty() && n==0) return;
                    input->setText(input->text()+QString::number(n));
                });
        }

        auto erase = new QPushButton("Sil");
        erase->setObjectName("erase");
        erase->setAutoDefault(false);
        grid->addWidget(erase,3,0);

        auto go = new QPushButton("Git");
        go->setObjectName("go");
        go->setEnabled(false);
        go->setDefault(true);
        grid->addWidget(go,3,2);

        auto cancel = new QPushButton("Vazgeç");
        cancel->setObjectName("cancel");
        cancel->setAutoDefault(false);
        layout->addWidget(cancel);

        connect(erase,&QPushButton::clicked,&dialog,[input] {
            auto text = input->text();
            text.chop(1);
            input->setText(text);
        });

        connect(input,&QLineEdit::textChanged,&dialog,
            [this,go,hint](const QString &text) {
                bool ok = false;
                int value = text.toInt(&ok);
                bool valid = ok && value>=1 && value<=pages;
                go->setEnabled(valid);

                if (!text.isEmpty() && !valid)
                    hint->setText(QString("Son sayfa: %1").arg(pages));
                else
                    hint->setText(QString("1 ile %1 arasında bir sayfa seçin").arg(pages));
            });

        connect(cancel,&QPushButton::clicked,
                &dialog,&QDialog::reject);
        connect(go,&QPushButton::clicked,
                &dialog,&QDialog::accept);

        if (dialog.exec()==QDialog::Accepted) {
            int target=input->text().toInt()-1;
            if (target>=0 && target<pages)
                turn(target-page);
        }
    }



    bool exportBusy = false;

    void saveRotatedPDF(QDialog *parent) {
        if (exportBusy || pages < 1) return;

        const QString program = "/usr/bin/qpdf";

        if (!QFileInfo(program).isExecutable()) {
            QMessageBox::warning(parent,"ETAPDF",
                "Kaydetmek için qpdf paketinin kurulması gerekiyor.");
            return;
        }

        QStringList groups[4];

        for (int i=0; i<pages;) {
            int angle = (documentRotation +
                         pageRotations.value(i,0)) % 4;
            int first = i++;

            while (i<pages &&
                   (documentRotation+pageRotations.value(i,0))%4
                   == angle) {
                ++i;
            }

            if (angle==0) continue;

            QString range = QString::number(first+1);
            if (i>first+1)
                range += "-" + QString::number(i);

            groups[angle].append(range);
        }

        QStringList args;

        for (int i=1;i<=3;++i) {
            if (!groups[i].isEmpty())
                args << QString("--rotate=+%1:%2")
                    .arg(i*90).arg(groups[i].join(","));
        }

        if (args.isEmpty()) {
            QMessageBox::information(parent,"ETAPDF",
                "Kaydedilecek döndürme işlemi bulunmuyor.");
            return;
        }

        QFileInfo source(path);
        QString input = source.absoluteFilePath();
        QString base = source.absolutePath()+"/"+
            source.completeBaseName()+"_dondurulmus";

        QString name = base+".pdf";
        int number = 2;

        while (QFileInfo::exists(name))
            name = base+"_"+QString::number(number++)+".pdf";

        QString output = QFileDialog::getSaveFileName(
            parent,"Döndürülmüş PDF olarak kaydet",
            name,"PDF dosyaları (*.pdf)",
            nullptr,QFileDialog::DontConfirmOverwrite);

        if (output.isEmpty()) return;

        if (!output.endsWith(".pdf",Qt::CaseInsensitive))
            output += ".pdf";

        output = QFileInfo(output).absoluteFilePath();


        QFileInfo destination(output);
        bool overwrite = destination.exists();
        struct stat originalStat{};

        if (destination.isSymLink() ||
            (overwrite && !destination.isFile())) {
            QMessageBox::warning(parent,"ETAPDF",
                "Lütfen normal bir PDF dosyası seçin.");
            return;
        }

        if (overwrite) {
            if (!destination.isWritable() ||
                ::stat(QFile::encodeName(output).constData(),
                       &originalStat)!=0) {
                QMessageBox::warning(parent,"ETAPDF",
                    "Bu dosyaya yazma izniniz yok.");
                return;
            }

            QMessageBox box(parent);
            box.setWindowTitle("Dosya zaten mevcut");
            box.setIcon(QMessageBox::Warning);
            box.setTextFormat(Qt::PlainText);

            box.setText(destination.fileName()+
                "\n\nBu dosyanın üzerine yazmak istiyor musunuz?");

            box.setInformativeText(
                "Mevcut dosyanın içeriği değiştirilecektir.");

            auto cancel = box.addButton(
                "Vazgeç",QMessageBox::RejectRole);

            auto replace = box.addButton(
                "Üzerine yaz",QMessageBox::AcceptRole);

            box.setDefaultButton(cancel);
            box.setEscapeButton(cancel);

            box.setStyleSheet(R"css(
                QMessageBox {
                    background:#f1f5f9;
                }
                QLabel {
                    color:#152c44;
                    font-size:19px;
                }
                QPushButton {
                    min-height:56px;
                    min-width:130px;
                    padding:0 14px;
                    font-size:18px;
                    font-weight:600;
                    border-radius:10px;
                    background:#dce5ef;
                    color:#172b43;
                }
            )css");

            replace->setStyleSheet(
                "background:#a33821;color:white;");

            box.exec();

            if (box.clickedButton()!=replace)
                return;
        }

        exportBusy = true;
        parent->setEnabled(false);
        parent->setWindowTitle("PDF kaydediliyor…");

        auto loaded = std::make_shared<PDF>();
        const int expectedPages = pages;
        const int savedPage = page;
        const double savedZoom = zoom;
        const bool savedWidth = widthMode;

        auto job = new QFutureWatcher<QString>(this);

        connect(job,&QFutureWatcher<QString>::finished,
                this,[this,job,output,parent,loaded,
                      savedPage,savedZoom,savedWidth] {

            exportBusy = false;
            auto error = job->result();
            job->deleteLater();

            parent->setEnabled(true);
            parent->setWindowTitle("Döndür");

            if (!error.isEmpty() || !*loaded) {
                QMessageBox::warning(
                    parent,"Kaydetme hatası",
                    error.isEmpty()
                    ? QString("Yeni PDF açılamadı.")
                    : error);
                return;
            }

            clearSearch();
            searchInput->clear();
            searchBar->hide();

            document = *loaded;
            setDocumentPath(output);
            pages = document->numPages();
            page = std::clamp(savedPage,0,pages-1);

            documentRotation = 0;
            pageRotations.clear();

            zoom = savedZoom;
            widthMode = savedWidth;
            centered = false;

            setWindowTitle(
                QFileInfo(output).fileName()+" — ETAPDF");

            parent->accept();
            request();
        });

        job->setFuture(QtConcurrent::run(
            [program,input,output,args,loaded,
             expectedPages,savedPage,overwrite,originalStat]() mutable -> QString {
                QTemporaryFile temp(
                    QFileInfo(output).absolutePath()+
                    "/.etapdf-XXXXXX");

                if (!temp.open())
                    return "Geçici dosya oluşturulamadı.";

                QString tmp = temp.fileName();
                temp.close();

                args.prepend(input);
                args.append(tmp);

                QProcess process;
                process.start(program,args);

                if (!process.waitForStarted())
                    return "qpdf başlatılamadı.";

                if (!process.waitForFinished(-1) ||
                    process.exitStatus()!=QProcess::NormalExit ||
                    process.exitCode()!=0) {
                    return QString("PDF oluşturulamadı.\n")+
                        QString::fromLocal8Bit(
                            process.readAllStandardError()).left(500);
                }

                {
                    auto check = Poppler::Document::load(tmp);
                    if (!check || check->isLocked() ||
                        check->numPages()!=expectedPages)
                        return "Oluşturulan PDF doğrulanamadı.";
                }


                if (overwrite) {
                    struct stat currentStat{};
                    auto target = QFile::encodeName(output);

                    if (::lstat(target.constData(),&currentStat)!=0 ||
                        !S_ISREG(currentStat.st_mode) ||
                        currentStat.st_dev!=originalStat.st_dev ||
                        currentStat.st_ino!=originalStat.st_ino ||
                        currentStat.st_size!=originalStat.st_size ||
                        currentStat.st_mtim.tv_sec!=originalStat.st_mtim.tv_sec ||
                        currentStat.st_mtim.tv_nsec!=originalStat.st_mtim.tv_nsec)
                        return "Dosya kayıt sırasında değişti. İşlem iptal edildi.";

                    auto temporary = QFile::encodeName(tmp);

                    if (::chmod(temporary.constData(),
                                originalStat.st_mode & 0777)!=0)
                        return "Dosya izinleri korunamadı.";

                    if (std::rename(temporary.constData(),
                                    target.constData())!=0)
                        return "Dosyanın üzerine yazılamadı.";
                } else {
                    if (!temp.rename(output))
                        return "Dosya kaydedilemedi. Farklı bir ad seçin.";
                }

                temp.setAutoRemove(false);

                auto pdf = Poppler::Document::load(output);

                if (!pdf || pdf->isLocked() ||
                    pdf->numPages()!=expectedPages ||
                    !pdf->page(savedPage)) {
                    return QString(
                        "PDF kaydedildi ancak açılamadı.\\n")+output;
                }

                pdf->setRenderHint(
                    Poppler::Document::Antialiasing,true);
                pdf->setRenderHint(
                    Poppler::Document::TextAntialiasing,true);

                *loaded = PDF(std::move(pdf));

                return QString();
            }
        ));
    }

    void rotateDialog() {
        if (pages < 1) return;

        const int savedDocumentRotation = documentRotation;
        const auto savedPageRotations = pageRotations;

        class RotationDialog : public QDialog {
        public:
            using QDialog::QDialog;

            void reject() override {
                if (isEnabled())
                    QDialog::reject();
            }
        };

        RotationDialog dialog(this);
        dialog.setWindowFlag(Qt::WindowCloseButtonHint,true);
        dialog.setWindowFlag(Qt::WindowContextHelpButtonHint,false);

        dialog.setWindowTitle("Döndür");
        dialog.setMinimumWidth(440);

        dialog.setStyleSheet(R"css(
            QDialog {
                background:#f1f5f9;
            }
            QLabel {
                background:transparent;
                color:#142b43;
                font-size:20px;
                font-weight:600;
            }
            QPushButton {
                background:#245580;
                color:white;
                font-size:19px;
                font-weight:600;
                min-height:62px;
                border-radius:12px;
                padding:0 14px;
            }
            QPushButton:pressed {
                background:#103652;
            }
            QPushButton#reset {
                background:#08746d;
            }

            QPushButton#saveCopy {
                background:#1765ad;
                color:white;
            }
            QPushButton#saveCopy:pressed {
                background:#10477a;
            }
            QPushButton#doneButton {
                background:#dce5ef;
                color:#172b43;
            }
        )css");

        auto layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(22,20,22,20);
        layout->setSpacing(12);

        auto addGroup = [&](QString title,bool all) {
            auto label = new QLabel(title);
            layout->addWidget(label);

            auto row = new QHBoxLayout;
            row->setSpacing(12);

            for (int delta : {-1,1}) {
                auto b = new QPushButton(
                    delta < 0 ? "↶  Sola 90°" : "↷  Sağa 90°");

                b->setAutoDefault(false);
                row->addWidget(b);

                connect(b,&QPushButton::clicked,&dialog,
                    [this,all,delta] {
                        if (all) {
                            pageRotations.clear();
                            documentRotation =
                                (documentRotation+delta+4)%4;
                        } else {
                            int angle =
                                (pageRotations.value(page,0)+delta+4)%4;

                            if (angle==0)
                                pageRotations.remove(page);
                            else
                                pageRotations.insert(page,angle);
                        }

                        centered = true;
                        focusHit = hitIndex >= 0 &&
                            hitIndex < hits.size() &&
                            hits[hitIndex].page == page;

                        request();
                    });
            }

            layout->addLayout(row);
        };

        addGroup(QString("Bu sayfa (%1)").arg(page+1),false);
        layout->addSpacing(6);
        addGroup("Tüm sayfalar",true);

        layout->addSpacing(8);

        auto reset = new QPushButton("Tüm döndürmeleri sıfırla");
        reset->setObjectName("reset");
        reset->setAutoDefault(false);
        layout->addWidget(reset);

        auto saveCopy = new QPushButton(
            "Döndürülmüş PDF olarak kaydet");
        saveCopy->setAutoDefault(false);
        saveCopy->setObjectName("saveCopy");
        layout->addWidget(saveCopy);

        connect(saveCopy,&QPushButton::clicked,
                &dialog,[this,&dialog] {
            saveRotatedPDF(&dialog);
        });

        auto doneButton = new QPushButton("Tamam");
        doneButton->setObjectName("doneButton");
        doneButton->setAutoDefault(false);
        layout->addWidget(doneButton);

        connect(reset,&QPushButton::clicked,&dialog,
            [this] {
                documentRotation = 0;
                pageRotations.clear();
                centered = true;
                request();
            });

        connect(doneButton,&QPushButton::clicked,
                &dialog,&QDialog::accept);


        if (dialog.exec() != QDialog::Accepted) {
            if (documentRotation != savedDocumentRotation ||
                pageRotations != savedPageRotations) {

                documentRotation = savedDocumentRotation;
                pageRotations = savedPageRotations;

                centered = true;
                focusHit = hitIndex >= 0 &&
                    hitIndex < hits.size() &&
                    hits[hitIndex].page == page;

                request();
            }
        }

    }

    QBoxLayout *body = nullptr;
    QFrame *tools = nullptr;
    QGridLayout *grid = nullptr;
    QVector<QWidget*> items;
    int dock = -1;
    int arrangement = -1;
    QString bottomStyle;

    void updateFullLabel() {
        full->setText(isFullScreen() ?
            (dock==2 ? "Tam ekrandan çık" : "Çık") :
            (dock==2 ? "Tam ekran" : "Tam ekran"));
        full->setAccessibleName(isFullScreen() ? "Tam ekrandan çık" : "Tam ekran");
    }

    void arrange(int edge) {
        if (!grid || items.size()!=16) return;
        int mode = edge==2 ? (width()<1320 ? 3 : 2) : edge;
        if (arrangement==mode) return;
        arrangement=mode;
        dock=edge;
        while (grid->count()) delete grid->takeAt(0);
        body->setDirection(edge==0 ? QBoxLayout::RightToLeft :
                           edge==1 ? QBoxLayout::LeftToRight :
                                     QBoxLayout::TopToBottom);
        tools->setSizePolicy(edge==2 ? QSizePolicy::Expanding : QSizePolicy::Fixed,
                             edge==2 ? QSizePolicy::Fixed : QSizePolicy::Expanding);
        const bool side = edge!=2;
        if (bottomStyle.isEmpty()) bottomStyle=tools->styleSheet();
        tools->setStyleSheet(side ? QStringLiteral(R"css(
            QPushButton {padding:0; min-width:0; min-height:0; font-size:14px; border-radius:7px;}
            QPushButton#symbol, QPushButton#move {font-size:22px;}
            QPushButton#move {border:1px solid #8da9c4;}
            QPushButton#move:disabled {color:#a2b4c6; border:1px dashed #a2b4c6;}
            QPushButton#counter {font-size:12px;}
            QPushButton#full {font-size:13px;}
            QLabel#info {font-size:13px;}
        )css") : bottomStyle);
        tools->setMinimumWidth(side ? 86 : 0);
        tools->setMaximumWidth(side ? 86 : QWIDGETSIZE_MAX);
        int m=side ? 4 : 6;
        grid->setContentsMargins(m,m,m,m);
        grid->setSpacing(side ? 3 : 5);
        grid->setAlignment(side ? Qt::AlignVCenter : Qt::AlignCenter);
        for (int i=0;i<16;++i) {
            auto w=items[i];
            grid->setRowStretch(i,side ? 1 : 0);
            w->setSizePolicy(side ? QSizePolicy::Ignored : QSizePolicy::Minimum,
                side ? QSizePolicy::Ignored : QSizePolicy::Fixed);
            w->setMinimumWidth(side ? 78 : (i==3 ? 108 : i==6 ? 76 : 0));
            w->setMaximumHeight(side ? 56 : QWIDGETSIZE_MAX);
        }
        updateFullLabel();
        if (status->text()=="Yükleniyor…" || status->text()=="…")
            status->setText(side ? "…" : "Yükleniyor…");
        for (int i=0;i<3;++i) items[13+i]->setEnabled(i!=edge);
        auto put=[this](int id,int r,int col,int span=1) {
            grid->addWidget(items[id],r,col,1,span);
        };
        if (mode==2) {
            for(int i=0;i<16;++i) put(i,0,i);
        } else if (mode==3) {
            for(int i=0;i<16;++i) put(i,i/8,i%8);
        } else {
            for (int i=0;i<16;++i) put(i,i,0);
        }
        tools->updateGeometry();
        layout()->activate();
        request();
    }

    void toggleFull() {
        if (isFullScreen()) {
            showMaximized();
            updateFullLabel();
        } else {
            showFullScreen();
            updateFullLabel();
        }
    }

    void setLocked(bool locked) {
        auto viewport = area->viewport();
        QScroller::scroller(viewport)->stop();

        if (locked) {
            QScroller::ungrabGesture(viewport);
        } else {
            QScroller::grabGesture(viewport,QScroller::TouchGesture);
        }

        area->setEnabled(!locked);
        lockButton->setText(locked ? "Kilidi aç" : "Kilitle");
    }

protected:
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        if (dock==2) arrange(2);
        request();
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Escape && isFullScreen())
            toggleFull();
        else if (e->key()==Qt::Key_Right)
            turn(1);
        else if (e->key()==Qt::Key_Left)
            turn(-1);
        else QWidget::keyPressEvent(e);
    }

public:
    void openPDF(const QString &file) {
        if (file.isEmpty()) return;
        clearSearch();
        searchBar->hide();
        searchInput->clear();
        documentRotation = 0;
        pageRotations.clear();
        document.reset();
        setDocumentPath(file);
        stack->setCurrentWidget(area);
        page = pages = 0;
        zoom = 1;
        widthMode = false;
        lockButton->setChecked(false);
        centered = true;
        canvas->clear();
        canvas->setText("PDF açılıyor…");
        canvas->adjustSize();
        setWindowTitle(QFileInfo(file).fileName()+" — ETAPDF");
        request();
    }

    Reader() {
        positions.setFallbacksEnabled(false);
        setWindowTitle("ETAPDF");
        resize(1200,720);
        setMinimumSize(900,480);

        setStyleSheet(R"css(
            QWidget {
                background:#eef2f7;
                font-family:"DejaVu Sans";
                font-size:17px;
            }
            QFrame#bar {
                background:#101e32;
                border:none;
            }
            QPushButton {
                background:#293e58;
                color:white;
                border:none;
                border-radius:12px;
                padding:0 10px;
                font-weight:600;
                min-height:60px;
                min-width:38px;
            }
            QPushButton:hover { background:#3c5877; }
            QPushButton:pressed { background:#49759c; }
            QPushButton:disabled { color:#8b9db0; background:#21334a; }
            QPushButton#open { background:#0969bd; }
            QPushButton#open:pressed { background:#064984; }
            QPushButton#full { background:#08746d; }
            QPushButton#full:pressed { background:#07534f; }
            QPushButton#symbol { font-size:36px; }

            QPushButton#counter {
                background:#245580;
                color:white;
                border:1px solid #527ca5;
                font-size:18px;
                font-weight:700;
            }
            QPushButton#counter:pressed {
                background:#1179c5;
            }
            QPushButton#counter:disabled {
                background:#21334a;
                color:#8b9db0;
            }
            QLabel#info {
                color:white;
                background:transparent;
                font-size:17px;
                font-weight:600;
            }
            
            QPushButton#hero {
                background:#0969bd;
                color:white;
                min-height:76px;
                min-width:260px;
                font-size:22px;
                border-radius:16px;
            }
            QPushButton#hero:hover { background:#07569c; }
            QPushButton#hero:pressed { background:#064581; }

            QPushButton#lock:checked {
                background:#a64310;
                color:white;
                border:2px solid #ffffff;
            }
            QPushButton#lock:checked:hover {
                background:#863407;
            }
            QLabel#title {
                font-size:46px;
                font-weight:800;
                color:#132b48;
            }
            QLabel#subtitle {
                font-size:19px;
                color:#485f78;
            }
            QLabel#canvas {
                color:#30455d;
                background:transparent;
                font-size:25px;
            }
            QScrollArea { border:none; }
            QScrollBar:vertical {
                width:16px;
                background:#dce3ea;
            }
            QScrollBar::handle:vertical {
                background:#8799ac;
                border-radius:7px;
                min-height:40px;
            }
        )css");

        auto root = new QVBoxLayout(this);
        root->setContentsMargins(0,0,0,0);
        root->setSpacing(0);

        area = new QScrollArea;
        area->setAlignment(Qt::AlignCenter);
        area->setWidgetResizable(false);
        canvas = new QLabel("ETAPDF\n\nBaşlamak için PDF Aç düğmesine dokunun.");
        canvas->setObjectName("canvas");
        canvas->setAlignment(Qt::AlignCenter);
        canvas->adjustSize();
        area->setWidget(canvas);

        QScroller::grabGesture(area->viewport(),QScroller::TouchGesture);
        
        stack = new QStackedWidget;
        auto welcome = new QWidget;
        auto intro = new QVBoxLayout(welcome);
        intro->setSpacing(16);
        intro->addStretch();

        auto title = new QLabel("ETAPDF");
        title->setObjectName("title");
        title->setAlignment(Qt::AlignCenter);
        intro->addWidget(title);

        auto subtitle = new QLabel("Etkileşimli Tahta PDF Okuyucu");
        subtitle->setObjectName("subtitle");
        subtitle->setAlignment(Qt::AlignCenter);
        intro->addWidget(subtitle);
        intro->addSpacing(16);

        auto hero = new QPushButton("PDF Aç");
        hero->setObjectName("hero");
        hero->setCursor(Qt::PointingHandCursor);
        intro->addWidget(hero,0,Qt::AlignHCenter);

        intro->addStretch();
        stack->addWidget(welcome);
        stack->addWidget(area);
        body = new QBoxLayout(QBoxLayout::TopToBottom);
        body->setSpacing(0);
        root->addLayout(body,1);
        body->addWidget(stack,1);
        tools = new QFrame;
        tools->setObjectName("bar");
        body->addWidget(tools);
        grid = new QGridLayout(tools);
        grid->setContentsMargins(6,6,6,6);
        grid->setSpacing(5);
        tools->setStyleSheet(R"css(
            QPushButton {padding:0 6px; min-width:38px; min-height:52px; font-size:16px;}
            QPushButton#symbol {font-size:27px;}
            QPushButton#move {font-size:26px; border:1px solid #8da9c4;}
            QPushButton#move:disabled {color:#a2b4c6; border:1px dashed #a2b4c6;}
        )css");
        auto button = [this](QString text,QString name="") {
            auto b = new QPushButton(text,tools);
            b->setObjectName(name);
            b->setCursor(Qt::PointingHandCursor);
            b->setFocusPolicy(Qt::NoFocus);
            b->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
            items.append(b);
            return b;
        };
        auto info = [this](int width) {
            auto l = new QLabel(tools);
            l->setObjectName("info");
            l->setMinimumWidth(width);
            l->setAlignment(Qt::AlignCenter);
            items.append(l);
            return l;
        };
        auto open = button("PDF Aç","open");
        searchButton = button("Ara");
        searchButton->setToolTip("PDF içinde ara");
        connect(searchButton,&QPushButton::clicked,
                this,&Reader::showSearch);
        connect(hero,&QPushButton::clicked,open,&QPushButton::click);


        prev = button("❮","symbol");
        prev->setAccessibleName("Önceki sayfa");
        counter = button("— / —","counter");
        counter->setMinimumWidth(108);
        counter->setAccessibleName("Sayfaya git");
        counter->setToolTip("Sayfaya git");
        connect(counter,&QPushButton::clicked,
                this,&Reader::goToPage);
        next = button("❯","symbol");
        next->setAccessibleName("Sonraki sayfa");


        minus = button("−","symbol");
        minus->setAccessibleName("Uzaklaştır");
        status = info(76);
        status->setText("100%");
        plus = button("+","symbol");
        plus->setAccessibleName("Yakınlaştır");
        fit = button("Sığdır");



        widthButton = button("Genişlik");
        rotateButton = button("Döndür");
        rotateButton->setAccessibleName("PDF döndür");
        connect(rotateButton,&QPushButton::clicked,
                this,&Reader::rotateDialog);
        lockButton = button("Kilitle","lock");
        lockButton->setCheckable(true);
        full = button("Tam ekran","full");

        connect(widthButton,&QPushButton::clicked,this,[this] {
            widthMode = true;
            zoom = 1.0;
            centered = true;
            request();
        });

        connect(lockButton,&QPushButton::toggled,
                this,&Reader::setLocked);

        const QStringList arrows={"←","→","↓"};
        const QStringList labels={"Sola taşı","Sağa taşı","Alta taşı"};
        for (int i=0;i<3;++i) {
            auto b=button(arrows[i],"move");
            b->setToolTip(labels[i]);
            b->setAccessibleName(labels[i]);
            connect(b,&QPushButton::clicked,this,[this,i] {
                if (dock!=i) arrange(i);
            });
        }
        createSearchBar(root);
        arrange(2);

        timer.setSingleShot(true);
        connect(&timer,&QTimer::timeout,this,&Reader::render);
        connect(&watcher,&QFutureWatcher<Result>::finished,
                this,&Reader::finished);

        connect(open,&QPushButton::clicked,this,[this] {
            openPDF(QFileDialog::getOpenFileName(
                this,"PDF Aç",QString(),"PDF dosyaları (*.pdf *.PDF)"));
        });
        connect(prev,&QPushButton::clicked,this,[this]{turn(-1);});
        connect(next,&QPushButton::clicked,this,[this]{turn(1);});
        connect(plus,&QPushButton::clicked,this,[this] {
            zoom = std::min(5.0,zoom*1.2);
            request();
        });
        connect(minus,&QPushButton::clicked,this,[this] {
            zoom = std::max(0.5,zoom/1.2);
            request();
        });
        connect(fit,&QPushButton::clicked,this,[this] {
            widthMode = false;
            zoom = 1.0;
            centered = true;
            request();
        });
        connect(full,&QPushButton::clicked,this,&Reader::toggleFull);
        controls();
    }
};

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("ETAPDF");
    app.setApplicationVersion("1.1.0");
    app.setStyle("Fusion");
    Reader reader;
    reader.showMaximized();
    if (argc>1) reader.openPDF(app.arguments().at(1));
    return app.exec();
}
