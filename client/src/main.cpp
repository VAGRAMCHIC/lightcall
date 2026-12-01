#include "app/call_controller.h"
#include "ui/main_window.h"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("LighiCall");
    app.setApplicationVersion("0.1.0");

    lighicall::CallController controller;
    lighicall::MainWindow window(&controller);
    window.show();

    return app.exec();
}
