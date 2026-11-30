#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>

namespace pdm::desktopQt
{
    class MainWindow final : public QWidget
    {
        Q_OBJECT

    private:
        QPushButton* m_selectDirBtn{ nullptr };
        QLineEdit* m_dirPathEdit{ nullptr };
        QPushButton* m_renameBtn{ nullptr };
        QProgressBar* m_progressBar{ nullptr };

    public:
        explicit MainWindow(QWidget* parent = nullptr);
    };
} // end namespace pdm::desktopQt

#endif // MAIN_WINDOW_H
