#include "rename_window.h"
#include "diagnostic/logger.h"
#include "job_params.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QVBoxLayout>
#include <qapplication.h>

namespace pdm::desktopQt
{

    RenameWindow::RenameWindow(RenameWindow::RenameCallback callback,
                               QWidget* parent)
        : QWidget{ parent }
        , m_renameCallback{ std::move(callback) }
    {
        setWindowTitle("PDM - Переименование сканов");
        resize(550, 160);
        auto* mainLayout{ new QVBoxLayout(this) };
        mainLayout->setSpacing(15);
        mainLayout->setContentsMargins(20, 20, 20, 20);

        // 1. Верхний ряд: кнопка слева + строка пути справа
        auto* topLayout{ new QHBoxLayout{} };
        m_selectDirBtn = new QPushButton{ "Выбрать папку", this };

        connect(m_selectDirBtn, &QPushButton::clicked, this, &RenameWindow::onSelectFolderClicked);

        m_dirPathEdit = new QLineEdit{ this };
        m_dirPathEdit->setPlaceholderText("Путь к каталогу со сканами...");
        m_dirPathEdit->setReadOnly(true);

        topLayout->addWidget(m_dirPathEdit, 1); // 1 = растягивать поле на всю доступную ширину
        topLayout->addWidget(m_selectDirBtn);
        mainLayout->addLayout(topLayout);

        // 2. Средний ряд: кнопка "Переименовать" по центру
        auto* centerLayout{ new QHBoxLayout{} };
        m_renameBtn = new QPushButton{ "Переименовать", this };

        connect(m_renameBtn, &QPushButton::clicked, this, &RenameWindow::onRenameClicked);

        m_renameBtn->setMinimumWidth(160);
        m_renameBtn->setMinimumHeight(32);
        m_renameBtn->setEnabled(false); // Неактивна, пока не выбрана папка

        centerLayout->addStretch();
        centerLayout->addWidget(m_renameBtn);
        centerLayout->addStretch();
        mainLayout->addLayout(centerLayout);

        // 3. Нижний ряд: прогресс-бар (изначально скрыт)
        m_progressBar = new QProgressBar{ this };
        m_progressBar->setValue(0);
        m_progressBar->setFormat("%v файлов из %m (%p%");
        m_progressBar->setTextVisible(true);
        m_progressBar->setVisible(false);
        m_progressBar->setAlignment(Qt::AlignCenter);
        m_progressBar->setStyleSheet(
            "QProgressBar {"
            "   border: 1px solid #bcbcbc;"
            "   border-radius: 3px;"
            "   text-align: center;"
            "   background-color: #e6e6e6;"
            "}"
            "QProgressBar::chunk {"
            "   background-color: #06b025;"
            "}"
            );
        mainLayout->addWidget(m_progressBar);

    #ifndef NDEBUG
        auto* debugLayout{ new QHBoxLayout{} };
        m_debugStampCheck = new QCheckBox{ "debug штампа", this };
        m_debugLinesCheck = new QCheckBox{ "debug линий", this };

        debugLayout->addStretch();
        debugLayout->addWidget(m_debugStampCheck);
        debugLayout->addWidget(m_debugLinesCheck);
        debugLayout->addStretch();

        mainLayout->addLayout(debugLayout);
    #endif
        mainLayout->addStretch();
    }




    void RenameWindow::onSelectFolderClicked()
    {
        auto directory{ QFileDialog::getExistingDirectory(this, "Выберите папку со сканами", m_dirPathEdit->text()) };
        if(!directory.isEmpty())
        {
            m_dirPathEdit->setText(directory);
            m_renameBtn->setEnabled(true);
        }
    }


    void RenameWindow::onRenameClicked()
    {
        if(!m_renameCallback)
        {
            pdm::shared::diagnostic::Logger::instance().error("RenameWindow::onRenameClicked(): empty callback m_renameCallback\n");
            return;
        }

        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(0);
        m_progressBar->setFormat("Поиск файлов...");

        m_progressBar->setVisible(true);
        QCoreApplication::processEvents();

        m_renameBtn->setEnabled(false);
        m_selectDirBtn->setEnabled(false);

        bool debugStamp{ false };
        bool debugLines{ false };

#ifndef NDEBUG
        debugStamp = m_debugStampCheck->isChecked();
        debugLines = m_debugLinesCheck->isChecked();
#endif

        shared::JobContext rename{[this](std::size_t current, std::size_t total){
            m_progressBar->setFormat("%v файлов из %m (%p%)");
            m_progressBar->setMaximum(total);
            m_progressBar->setValue(current);
            QApplication::processEvents(); // Принудительно перерисовываем окно
        }};

        m_renameCallback(m_dirPathEdit->text().toStdWString(),
                         debugStamp,
                         debugLines,
                         rename);

        QMessageBox::information(this, "Готово", "Переименование завершено");

        m_progressBar->setVisible(false);
        m_progressBar->setValue(0);

        m_selectDirBtn->setEnabled(true);
    }
} // end namespace pdm::desktopQt
