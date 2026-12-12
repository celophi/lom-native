#include "window/launcher_window.h"
#include "services/launcher_dialogs.h"

#include "dialogs/game_files_dialog.h"
#include "lom/launcher/common/files_provider.h"
#include "lom/launcher/common/remaster_install.h"
#include "pages/ready_page.h"
#include "window/ui_text.h"

#include <QDir>
#include <QMessageBox>

#include <filesystem>
#include <map>
#include <optional>
#include <vector>

namespace lom::launcher {

namespace {
/** Where Steam is: LOM_STEAM_ROOT when it's set (the tests use it), otherwise the usual places. */
std::vector<std::filesystem::path> steam_roots() {
    const QString chosen = qEnvironmentVariable("LOM_STEAM_ROOT");

    if (!chosen.isEmpty()) {
        return {AppPaths::to_path(chosen)};
    }

    return RemasterInstall::default_steam_roots(AppPaths::to_path(QDir::homePath()));
}
}

std::filesystem::path LauncherWindow::remaster_folder() const {
    if (!settings_.use_remaster) {
        return {};
    }

    if (!settings_.remaster_root.empty()) {
        return RemasterInstall::looks_like(settings_.remaster_root) ? settings_.remaster_root : std::filesystem::path();
    }

    return RemasterInstall::find(steam_roots()).value_or(std::filesystem::path());
}

QString LauncherWindow::remaster_status() const {
    if (!remaster_folder().empty()) {
        return ui_text::remaster_in_use;
    }

    return settings_.use_remaster ? QString(ui_text::remaster_hint) : QString();
}

void LauncherWindow::show_remaster(GameFilesDialog& dialog) const {
    const std::filesystem::path chosen = settings_.remaster_root;
    QString where;

    if (!chosen.empty()) {
        where = RemasterInstall::looks_like(chosen) ? QString(ui_text::remaster_chosen).arg(AppPaths::to_text(chosen))
                                                    : QString(ui_text::remaster_not_it).arg(AppPaths::to_text(chosen));
    } else if (const auto found = RemasterInstall::find(steam_roots())) {
        where = QString(ui_text::remaster_found).arg(AppPaths::to_text(*found));
    } else {
        where = ui_text::remaster_not_found;
    }

    dialog.set_remaster(settings_.use_remaster, where);
}

void LauncherWindow::open_game_files() {
    const ReleaseCatalog::Release* release = settings_.active_installation ? active_release() : nullptr;
    std::vector<GameFilesEdition> editions;

    for (const ReleaseCatalog::Release& edition : catalog_.releases()) {
        if (edition.runtime.empty()) {
            continue;
        }

        const auto set_up = settings_.installations.find(edition.id);
        editions.push_back({QString::fromStdString(edition.id), QString::fromStdString(edition.display_name),
                            set_up == settings_.installations.end() ? QString() : AppPaths::to_text(set_up->second.data_path)});
    }

    for (const ReleaseCatalog::Release& edition : catalog_.releases()) {
        const auto set_up = settings_.installations.find(edition.id + Installation::modified_suffix);

        if (!edition.runtime.empty() && set_up != settings_.installations.end()) {
            editions.push_back({QString::fromStdString(set_up->first), edition_name(edition, true), AppPaths::to_text(set_up->second.data_path), true});
        }
    }

    GameFilesDialog dialog(editions, release ? QString::fromStdString(active_key()) : QString(), AppPaths::to_text(games_root()), game_running(), this);
    show_remaster(dialog);
    enum class Then { Nothing, SetUp, Verify, Remove };
    Then then = Then::Nothing;
    std::string chosen;
    bool switched = false;

    connect(&dialog, &GameFilesDialog::version_chosen, this, [this, &switched](const QString& id) {
        switched = switch_version(id.toStdString()) || switched;
    });
    connect(&dialog, &GameFilesDialog::set_up, this, [&dialog, &then, &chosen](const QString& id) {
        chosen = id.toStdString();
        then = Then::SetUp;
        dialog.accept();
    });
    connect(&dialog, &GameFilesDialog::remove_modified, this, [&dialog, &then, &chosen](const QString& id) {
        chosen = id.toStdString();
        then = Then::Remove;
        dialog.accept();
    });
    connect(&dialog, &GameFilesDialog::show_game_files, this, [this](const QString& id) {
        const auto set_up = settings_.installations.find(id.toStdString());

        if (set_up != settings_.installations.end()) {
            services_.desktop->open_folder(AppPaths::to_text(set_up->second.data_path));
        }
    });
    connect(&dialog, &GameFilesDialog::verify_game_files, this, [&dialog, &then]() {
        then = Then::Verify;
        dialog.accept();
    });
    connect(&dialog, &GameFilesDialog::change_games_root, this, [this, &dialog]() {
        if (change_games_root(&dialog)) {
            dialog.set_games_root(AppPaths::to_text(games_root()));
        }
    });
    connect(&dialog, &GameFilesDialog::use_remaster_changed, this, [this](bool enabled) {
        settings_.use_remaster = enabled;
        save_settings_or_warn();
    });
    connect(&dialog, &GameFilesDialog::choose_remaster, this, [this, &dialog]() {
        const QString start = AppPaths::to_text(remaster_folder());
        const QString chosen = LauncherDialogs(*services_.dialogs).choose_remaster_folder(&dialog, start);

        if (chosen.isEmpty()) {
            return;
        }

        settings_.remaster_root = AppPaths::to_path(chosen);
        save_settings_or_warn();
        show_remaster(dialog);
    });
    connect(&dialog, &GameFilesDialog::find_remaster, this, [this, &dialog]() {
        settings_.remaster_root.clear();
        save_settings_or_warn();
        show_remaster(dialog);
    });
    dialog.exec();

    switch (then) {
    case Then::SetUp:
        set_up_edition(chosen);
        break;
    case Then::Verify:
        validate_installation(true);
        break;
    case Then::Remove:
        remove_modified_disc(chosen);
        break;
    case Then::Nothing:
        if (switched) {
            validate_installation(false);
        } else {
            ready_->set_remaster_status(remaster_status());
        }

        break;
    }
}

void LauncherWindow::remove_modified_disc(const std::string& key) {
    const auto found = settings_.installations.find(key);
    const ReleaseCatalog::Release* release = found == settings_.installations.end() ? nullptr : catalog_.by_id(found->second.release_id);

    if (release == nullptr || !found->second.modified || game_running()) {
        return;
    }

    const Installation installation = found->second;
    const std::filesystem::path chosen_saves = settings_.save_root(key);
    const QString saves = AppPaths::to_text(chosen_saves.empty() ? paths_.default_save_root(key) : chosen_saves);
    const QString folder = AppPaths::to_text(installation.data_path.parent_path());

    if (QMessageBox::question(this, QString(ui_text::remove_disc_title).arg(edition_name(*release, true)),
                              QString(ui_text::remove_disc_body).arg(folder, saves)) != QMessageBox::Yes) {
        return;
    }

    const std::optional<Installation> previous = settings_.active_installation;
    const std::map<std::string, Installation> previous_set_up = settings_.installations;
    const bool was_active = active_key() == key;
    settings_.installations.erase(key);

    if (was_active) {
        const auto original = settings_.installations.find(release->id);
        const auto next = original != settings_.installations.end() ? original : settings_.installations.begin();
        settings_.active_installation = next == settings_.installations.end() ? std::nullopt : std::optional<Installation>(next->second);
    }

    if (!save_settings_or_warn()) {
        settings_.active_installation = previous;
        settings_.installations = previous_set_up;
        return;
    }

    std::error_code code;
    files_provider().remove(paths_.snapshot_file(installation.data_path, installation.manifest_sha256), code);
    std::string error;

    if (!DiscImporter::remove_modified(installation, error)) {
        QMessageBox::warning(this, ui_text::game_files, QString(ui_text::remove_disc_failed).arg(QString::fromStdString(error), folder));
    }

    if (!settings_.active_installation) {
        show_welcome();
    } else if (was_active) {
        validate_installation(false);
    }
}
}
