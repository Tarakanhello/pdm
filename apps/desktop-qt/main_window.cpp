#include "main_window.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace pdm::desktopQt
{

    MainWindow::MainWindow(QWidget* parent)
        : QWidget{ parent }
    {
        setWindowTitle("PDM - Переименование сканов");
        resize(550, 160);
        auto* mainLayout{ new QVBoxLayout(this) };
        mainLayout->setSpacing(15);
        mainLayout->setContentsMargins(20, 20, 20, 20);

        // 1. Верхний ряд: кнопка слева + строка пути справа
        auto* topLayout{ new QHBoxLayout{} };
        m_selectDirBtn = new QPushButton{ "Выбрать папку", this };
        m_dirPathEdit = new QLineEdit{ this };
        m_dirPathEdit->setPlaceholderText("Путь к каталогу со сканами...");
        m_dirPathEdit->setReadOnly(true);

        topLayout->addWidget(m_dirPathEdit, 1); // 1 = растягивать поле на всю доступную ширину
        topLayout->addWidget(m_selectDirBtn);
        mainLayout->addLayout(topLayout);

        // 2. Средний ряд: кнопка "Переименовать" по центру
        auto* centerLayout{ new QHBoxLayout{} };
        m_renameBtn = new QPushButton{ "Переименовать", this };
        m_renameBtn->setMinimumWidth(160);
        m_renameBtn->setMinimumHeight(32);
        m_renameBtn->setEnabled(false); // Неактивна, пока не выбрана папка

        centerLayout->addStretch();
        centerLayout->addWidget(m_renameBtn);
        centerLayout->addStretch();
        mainLayout->addLayout(centerLayout);

        // 3. Нижний ряд: прогресс-бар (изначально скрыт)
        m_progressBar = new QProgressBar{ this };
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(0);
        m_progressBar->setVisible(false);
        mainLayout->addWidget(m_progressBar);

        mainLayout->addStretch();
    }
} // end namespace pdm::desktopQt
