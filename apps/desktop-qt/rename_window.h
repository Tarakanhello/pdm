#ifndef RENAME_WINDOW_H
#define RENAME_WINDOW_H

#include <QCheckBox>
#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>

#include <filesystem>
#include <functional>

namespace pdm::desktopQt
{
    class RenameWindow final : public QWidget
    {
        Q_OBJECT
    public:
        using RenameCallback = std::function<void(const std::filesystem::path& scansDir,
                                                  bool debugStamp,
                                                  bool debugLines)>;

    private:
        QPushButton* m_selectDirBtn{ nullptr };
        QLineEdit* m_dirPathEdit{ nullptr };
        QPushButton* m_renameBtn{ nullptr };
        QProgressBar* m_progressBar{ nullptr };
#ifndef NDEBUG
        QCheckBox* m_debugStampCheck{ nullptr };
        QCheckBox* m_debugLinesCheck{ nullptr };
#endif
        RenameCallback m_renameCallback{ nullptr };

    private slots:
        void onSelectFolderClicked();
        void onRenameClicked();

    public:
        explicit RenameWindow(RenameCallback callback,
                              QWidget* parent = nullptr);
    };
} // end namespace pdm::desktopQt

#endif // RENAME_WINDOW_H
