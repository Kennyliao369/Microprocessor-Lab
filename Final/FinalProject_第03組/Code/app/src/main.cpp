// 阿爾法智慧宅 中控台 進入點
//
// 用法：./build/alpha_home [設定檔]
//   沒指定時依序找：執行檔旁邊、執行檔上一層的 alpha_home.ini
#include <QApplication>
#include <QDir>
#include <QFileInfo>

#include "App.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    QString config;
    if (argc > 1) {
        config = QString::fromLocal8Bit(argv[1]);
    } else {
        const QDir bin(QCoreApplication::applicationDirPath());
        config = bin.filePath("alpha_home.ini");
        if (!QFileInfo::exists(config))
            config = bin.filePath("../alpha_home.ini");
    }

    App app(config);
    app.start();
    return a.exec();
}
