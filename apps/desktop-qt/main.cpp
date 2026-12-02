#include <QApplication>

#include <filesystem>
#include <iostream>

#include "build_core.h"
#include "job_params.h"
#include "path_utils.h"
#include "rename_keys.h" // Включаем только ключи, не включая сам модуль!
#include "rename_window.h"


int main(int argc, char* argv[])
{
    QApplication app{ argc, argv };

    auto& logger{ pdm::shared::diagnostic::Logger::instance() };
    logger.init(std::filesystem::path{ std::filesystem::current_path() / "logs" });
    logger.info("=== Run PDM System ===\n");

    auto core{ pdm::composition::BuildCore() };

    auto renameCallback{ [&core](const std::filesystem::path& path,
                                          bool debugStamp,
                                          bool debugLines,
                                          const pdm::shared::JobContext& context){
        pdm::shared::JobParams params;

        params.set(pdm::modules::rename::keys::scansFolder, pdm::utilities::pathToUtf8(path));
        params.set(pdm::modules::rename::keys::debugStamp, debugStamp ? "true" : "false");
        params.set(pdm::modules::rename::keys::debugLines, debugLines ? "true" : "false");
        core->runModule("rename", params, context);
    }};



    pdm::desktopQt::RenameWindow renameWindow{ renameCallback };

    renameWindow.show();


    return app.exec();
}
