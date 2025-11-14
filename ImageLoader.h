#ifndef IMAGELOADER_H
#define IMAGELOADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkCookie>
#include <QJsonObject>

class ImageLoader : public QObject
{
    Q_OBJECT

public:
    explicit ImageLoader(QObject *parent = nullptr);
    void loadImagesFromServer(const QList<QNetworkCookie> &authCookies);
    void showApiResponseDialog(const QJsonObject &serverData, QWidget *parent = nullptr);

signals:
    void imagesLoaded(const QJsonObject &serverData);
    void loadError(const QString &errorMessage);
    void imageSelected(const QPixmap &pixmap); // сигнал с выбранным изображением

private slots:
    //void onRequestFinished();
     void onRequestFinished(QNetworkAccessManager *networkManager, QNetworkReply *reply);

private:
    QString getBaseUrl() const;  // ← Добавили приватный метод
    QNetworkAccessManager *m_networkManager;
    //QNetworkReply *m_currentReply;
};

#endif // IMAGELOADER_H
