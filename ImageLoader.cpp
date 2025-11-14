#include "ImageLoader.h"
#include "CacheManager.h"
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QDebug>
#include <QDialog>
#include <QVBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QGridLayout>
#include <QPushButton>
#include <QMessageBox>
#include <QEventLoop>
#include <QHBoxLayout>

ImageLoader::ImageLoader(QObject *parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
   // , m_currentReply(nullptr)
{
}


// ДОБАВЛЯЕМ МЕТОД ДЛЯ ПОЛУЧЕНИЯ BASE_URL ↓
QString ImageLoader::getBaseUrl() const
{
    QString cachedIp = CacheManager::instance().getServerIp();
    if (!cachedIp.isEmpty()) {
        return "http://" + cachedIp + ":8081";
    }
    return "";
}


void ImageLoader::loadImagesFromServer(const QList<QNetworkCookie> &authCookies)
{
    QNetworkAccessManager *networkManager = new QNetworkAccessManager(this);
    QNetworkReply *reply = nullptr;


    // ПОЛУЧАЕМ baseUrl ↓
    QString baseUrl = getBaseUrl();
    if (baseUrl.isEmpty()) {
        emit loadError("URL сервера не настроен");
        return;
    }

    QUrl url(baseUrl + "/api/device-images");
    QNetworkRequest request(url);

    qDebug() << "ImageLoader: Loading images from:" << url.toString();

    // Добавляем cookies авторизации к запросу
    if (!authCookies.isEmpty()) {
        QByteArray cookieHeader;
        for (const QNetworkCookie &cookie : authCookies) {
            if (!cookieHeader.isEmpty()) {
                cookieHeader.append("; ");
            }
            cookieHeader.append(cookie.toRawForm());
        }
        request.setRawHeader("Cookie", cookieHeader);
        qDebug() << "ImageLoader: Sending cookies:" << cookieHeader;
    } else {
        emit loadError("Отсутствует авторизация");
        return;
    }

    // Выполняем запрос
    reply = networkManager->get(request);

    // Подключаем обработчики с захватом менеджера и reply
    connect(reply, &QNetworkReply::finished, this, [this, networkManager, reply]() {
        onRequestFinished(networkManager, reply);
    });
}



void ImageLoader::onRequestFinished(QNetworkAccessManager *networkManager, QNetworkReply *reply)
{

    // Автоматическая очистка ресурсов при выходе из области видимости
    auto cleanup = [&]() {
        if (networkManager) {
            networkManager->deleteLater();
        }
        if (reply) {
            reply->deleteLater();
        }
    };

    if (reply->error() == QNetworkReply::NoError) {
        QByteArray response = reply->readAll();
        QJsonDocument doc = QJsonDocument::fromJson(response);

        if (doc.isObject()) {
            QJsonObject root = doc.object();
            emit imagesLoaded(root);
            qDebug() << "ImageLoader: Parallel request completed successfully";
        } else {
            emit loadError("Некорректный ответ от сервера");
        }
    } else if (reply->error() != QNetworkReply::OperationCanceledError) {
        QString errorString = QString("Не удалось загрузить список изображений с сервера: %1")
                                  .arg(reply->errorString());
        emit loadError(errorString);
    }

    cleanup();
}


void ImageLoader::showApiResponseDialog(const QJsonObject &serverData, QWidget *parent)
{
    static bool isDialogOpen = false;

    if (isDialogOpen) {
        return;
    }

    isDialogOpen = true;

    // Создаем диалоговое окно
    QWidget *dialog = new QWidget(parent);
    dialog->setWindowTitle("Выберите изображение с сервера");
    dialog->setMinimumSize(800, 600);
    dialog->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setStyleSheet("background-color: white;");

    connect(dialog, &QWidget::destroyed, [&isDialogOpen]() {
        isDialogOpen = false;
    });

    // Основной layout диалога
    QVBoxLayout *mainLayout = new QVBoxLayout(dialog);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    // Добавляем информацию о текущем выборе
    QLabel *infoLabel = new QLabel("Доступные изображения");
    infoLabel->setStyleSheet("font-weight: bold; font-size: 12pt; color: #333; padding: 10px;");
    infoLabel->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(infoLabel);

    // Создаем область прокрутки для изображений
    QScrollArea *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background-color: white; border: none; }");

    QWidget *container = new QWidget();
    container->setStyleSheet("background-color: white;");

    // Сеточный layout для расположения изображений
    QGridLayout *gridLayout = new QGridLayout(container);
    gridLayout->setSpacing(15);
    gridLayout->setAlignment(Qt::AlignTop);
    gridLayout->setContentsMargins(10, 10, 10, 10);

    int row = 0;
    int col = 0;
    const int maxCols = 4;

    QList<QPair<QPixmap, QString>> availableImages;

    // Парсим данные сервера
    if (serverData.contains("images") && serverData["images"].isObject()) {
        QJsonObject images = serverData["images"].toObject();

        // Перебираем категории изображений
        for (const QString &category : images.keys()) {
            if (images[category].isArray()) {
                QJsonArray imageArray = images[category].toArray();
                // Перебираем изображения в категории
                for (const QJsonValue &value : imageArray) {
                    QJsonObject imageObj = value.toObject();
                    if (imageObj.contains("data") && imageObj.contains("original_name")) {
                        QString imageData = imageObj["data"].toString();
                        QString originalName = imageObj["original_name"].toString();

                        // Обрабатываем data URL если необходимо
                        if (imageData.startsWith("data:")) {
                            int commaIndex = imageData.indexOf(',');
                            if (commaIndex != -1) {
                                imageData = imageData.mid(commaIndex + 1);
                            }
                        }

                        // Декодируем base64 данные
                        QByteArray imageBytes = QByteArray::fromBase64(imageData.toUtf8());
                        QPixmap pixmap;
                        pixmap.loadFromData(imageBytes);

                        if (!pixmap.isNull()) {
                            int currentIndex = availableImages.size();
                            availableImages.append(qMakePair(pixmap, originalName));

                            // Создаем кнопку для изображения
                            QPushButton *imageButton = new QPushButton();
                            QPixmap scaledPixmap = pixmap.scaled(100, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                            imageButton->setIcon(QIcon(scaledPixmap));
                            imageButton->setIconSize(QSize(100, 100));
                            imageButton->setFixedSize(120, 120);
                            imageButton->setToolTip(originalName);

                            imageButton->setStyleSheet(
                                "QPushButton {"
                                "    border: 2px solid #E0E0E0;"
                                "    background-color: white;"
                                "    border-radius: 5px;"
                                "}"
                                "QPushButton:hover {"
                                "    border: 2px solid #0078D7;"
                                "    background-color: #F0F8FF;"
                                "}"
                                "QPushButton:pressed {"
                                "    border: 2px solid #005A9E;"
                                "    background-color: #E0F0FF;"
                                "}"
                                );

                            // Создаем метку с именем файла
                            QLabel *nameLabel = new QLabel(originalName);
                            nameLabel->setAlignment(Qt::AlignCenter);
                            nameLabel->setWordWrap(true);
                            nameLabel->setMaximumWidth(120);
                            nameLabel->setStyleSheet(
                                "QLabel { "
                                "    background-color: transparent; "
                                "    color: black; "
                                "    font-size: 10pt; "
                                "    padding: 2px; "
                                "}"
                                );

                            // Создаем виджет для элемента
                            QWidget *itemWidget = new QWidget();
                            itemWidget->setStyleSheet("background-color: white; border: none;");

                            QVBoxLayout *itemLayout = new QVBoxLayout(itemWidget);
                            itemLayout->setSpacing(5);
                            itemLayout->setContentsMargins(5, 5, 5, 5);
                            itemLayout->addWidget(imageButton, 0, Qt::AlignHCenter);
                            itemLayout->addWidget(nameLabel, 0, Qt::AlignHCenter);

                            itemWidget->setFixedSize(140, 150);

                            // Обработчик клика на кнопку изображения
                            connect(imageButton, &QPushButton::clicked, [dialog, currentIndex, &availableImages, this, &isDialogOpen]() {
                                // ИСПУСКАЕМ СИГНАЛ imageSelected
                                emit imageSelected(availableImages[currentIndex].first);
                                qDebug() << "ImageLoader: imageSelected signal emitted";

                                isDialogOpen = false;
                                dialog->close();
                            });

                            // Добавляем элемент в сетку
                            gridLayout->addWidget(itemWidget, row, col, Qt::AlignCenter);

                            col++;
                            if (col >= maxCols) {
                                col = 0;
                                row++;
                            }
                        }
                    }
                }
            }
        }
    }

    // Если изображений нет - показываем сообщение
    if (gridLayout->count() == 0) {
        QLabel *emptyLabel = new QLabel("На сервере нет изображений");
        emptyLabel->setAlignment(Qt::AlignCenter);
        emptyLabel->setStyleSheet(
            "QLabel { "
            "    font-size: 14pt; "
            "    color: #666; "
            "    background-color: white; "
            "    padding: 20px; "
            "}"
            );
        gridLayout->addWidget(emptyLabel, 0, 0, 1, maxCols, Qt::AlignCenter);
    }

    scrollArea->setWidget(container);
    mainLayout->addWidget(scrollArea);

    // Добавляем кнопку закрытия
    QPushButton *closeButton = new QPushButton("Закрыть");
    closeButton->setStyleSheet(
        "QPushButton {"
        "    background-color: #6B7280;"
        "    color: white;"
        "    border: none;"
        "    border-radius: 4px;"
        "    padding: 8px 16px;"
        "    font-size: 10pt;"
        "}"
        "QPushButton:hover {"
        "    background-color: #4B5563;"
        "}"
        "QPushButton:pressed {"
        "    background-color: #374151;"
        "}"
        );
    connect(closeButton, &QPushButton::clicked, dialog, &QWidget::close);

    QHBoxLayout *buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(closeButton);
    mainLayout->addLayout(buttonLayout);

    dialog->show();

    // Создаем цикл событий для модального поведения
    QEventLoop loop;
    connect(dialog, &QWidget::destroyed, &loop, &QEventLoop::quit);
    loop.exec();
}
