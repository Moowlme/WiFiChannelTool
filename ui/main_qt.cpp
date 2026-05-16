#include "MainWindow.h"

#include <QApplication>
#include <QLabel>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("WiFi Channel Tool");
    QApplication::setOrganizationName("WiFiChannelTool");

    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == "--smoke") {
            QLabel label("WiFi Channel Tool smoke test");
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
