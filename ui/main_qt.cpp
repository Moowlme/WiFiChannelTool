#include "MainWindow.h"

#include <QApplication>
#include <QLabel>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("WiFi 信道工具");
    QApplication::setOrganizationName("WiFiChannelTool");

    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == "--smoke") {
            QLabel label("WiFi 信道工具冒烟测试");
            label.resize(320, 80);
            label.show();
            return app.exec();
        }
    }

    MainWindow window;
    window.resize(1180, 760);
    window.show();

    return app.exec();
}
