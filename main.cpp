#include "mainwindow.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setApplicationName("ChazarIDE");
    a.setOrganizationName("ChazarIDE");
    a.setWindowIcon(QIcon(":/icon.svg"));

    MainWindow w;
    w.setWindowTitle("ChazarIDE");
    w.show();
    return a.exec();
}
