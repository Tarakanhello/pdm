#include <QApplication>
#include "main_window.h"

int main(int argc, char* argv[])
{
    QApplication app{ argc, argv };

    pdm::desktopQt::MainWindow window{};

    window.show();

    return app.exec();
}
