#include "../../support/disc_fixture.h"
#include "../../support/synthetic_disc.h"
#include "dialogs/game_files_dialog.h"
#include "launcher_spec.h"
#include "lom/launcher/disc/disc_importer.h"
#include "lom/launcher/disc/file_manifest.h"
#include "pages/problem_page.h"
#include "pages/ready_page.h"
#include "window/launcher_window.h"
#include "spec.h"
#include "spec_matchers.h"
#include "spec_printers.h"

#include <QDialog>
#include <QPushButton>
#include <QRadioButton>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

using namespace lom::launcher;
using namespace lom::launcher::test;

namespace {
struct UseModifiedDiscSpecification : LauncherSpec {
    /**
     * @brief Choose a BIN of the supported edition with a file added, as a translation patch might.
     */
    UseModifiedDiscSpecification() {
        SyntheticDisc translated = DiscFixture::standard_disc();
        translated.add("BIN/MOD.BIN", {1, 2, 3});
        SyntheticDisc::write(profile / "Translated.bin", translated.raw());
        disc_image_choice = shown(profile / "Translated.bin");
    }

    /**
     * @brief Find the one folder a modified disc was set up in, spelled the way the launcher spells it.
     * @return Its installation folder, holding data and the receipt, or empty when there isn't exactly one.
     */
    std::filesystem::path the_modified_installation() const {
        const std::filesystem::path games = data_directory / "games" / "us-modified";
        std::vector<std::filesystem::path> found;

        for (const FileEntry& entry : disk::list(games, true)) {
            if (entry.path.filename() == DiscImporter::receipt_file) {
                const std::filesystem::path folder = entry.path.parent_path();
                found.push_back(games / folder.parent_path().filename() / folder.filename());
            }
        }

        return found.size() == 1 ? found.front() : std::filesystem::path();
    }

    /**
     * @brief Count the files under a folder.
     * @param folder Folder; absent counts as empty.
     * @return Number of regular files.
     */
    static std::size_t files_under(const std::filesystem::path& folder) {
        std::size_t count = 0;

        for (const FileEntry& entry : disk::list(folder, true)) {
            count += entry.regular ? 1 : 0;
        }

        return count;
    }

    /**
     * @brief Open the Game files window and do something in it, then close it.
     * @param action What to do with the window.
     */
    void in_the_game_files_window(std::function<void(QDialog* dialog)> action) {
        given_the_next_dialog_is_answered([action](QWidget* dialog) {
            auto* window = static_cast<QDialog*>(dialog);
            action(window);

            if (window->isVisible()) {
                window->reject();
            }
        });
        press(ReadyPage::game_files_name);
    }

    /**
     * @brief Press Remove on the modified disc in the Game files window, and answer the question that asks first.
     * @param answer The button to answer with.
     */
    void remove_the_modified_disc_answering(const QString& answer) {
        given_the_next_dialog_is_answered([](QWidget* dialog) {
            dialog->findChild<QPushButton*>(GameFilesDialog::remove_name("us-modified"))->click();
        });
        given_the_next_message_is_answered_with(answer);
        press(ReadyPage::game_files_name);
    }

    /**
     * @brief Set up the supported edition from a folder, then the modified disc beside it, which is played.
     */
    void given_both_discs_are_set_up() {
        given_the_game_is_set_up_from(given_an_extracted_folder("Legend of Mana"));
        open_launcher();
        given_the_next_dialog_is_answered([](QWidget* dialog) {
            dialog->findChild<QPushButton*>(GameFilesDialog::set_up_name("us"))->click();
        });
        press(ReadyPage::game_files_name);
        press("browseImageButton");
        press(ProblemPage::secondary_name);
    }
};

}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should warn that it isn't supported and name the files that differ") {
    open_launcher();

    press("browseImageButton");

    EXPECT_EQ(heading(), "This disc has been modified");
    EXPECT_THAT(text_of(ProblemPage::body_name), StartsWithText("This is the North American version (NTSC-U), but some of its files have been changed"));
    EXPECT_THAT(text_of(ProblemPage::body_name), ContainsText("Modified discs aren't supported."));
    EXPECT_THAT(text_of(ProblemPage::details_name), ContainsText("Files that differ from the supported edition (1):\n  BIN/MOD.BIN"));
    EXPECT_EQ(files_under(data_directory / "games"), 0u);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should keep no game files when another source is chosen instead") {
    open_launcher();
    press("browseImageButton");

    press(ProblemPage::primary_name);

    EXPECT_EQ(heading(), "Welcome");
    EXPECT_EQ(files_under(data_directory / "games"), 0u);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should set it up as a modified disc when it's used anyway") {
    open_launcher();
    press("browseImageButton");

    press(ProblemPage::secondary_name);

    EXPECT_EQ(heading(), "Ready to play");
    EXPECT_EQ(text_of(ReadyPage::edition_name), "North American version (NTSC-U), modified disc installed");
    const Json active = settings_member("active_installation");
    EXPECT_EQ(active.find("release")->as_string(), "us");
    EXPECT_TRUE(active.find("modified")->as_bool(false));
    EXPECT_EQ(std::filesystem::u8path(active.find("data_path")->as_string()), the_modified_installation() / DiscImporter::data_directory);
    EXPECT_EQ(disk::file_size(the_modified_installation() / DiscImporter::data_directory / "BIN" / "MOD.BIN"), 3);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should record it as modified, with the files it was set up with") {
    open_launcher();
    press("browseImageButton");

    press(ProblemPage::secondary_name);

    const std::filesystem::path installation = the_modified_installation();
    ASSERT_FALSE(installation.empty());
    EXPECT_EQ(read_json(installation / DiscImporter::receipt_file).find("verification")->as_string(), "modified");
    FileManifest files;
    ASSERT_TRUE(files.load(installation / DiscImporter::modified_files_file, nullptr));
    EXPECT_EQ(files.release_id, "us");
    EXPECT_EQ(files.entries.size(), 6u);
    ASSERT_NE(files.find("BIN/MOD.BIN"), nullptr);
    EXPECT_EQ(files.find("BIN/MOD.BIN")->bytes, 3u);
    EXPECT_EQ(files.aggregate_sha256(), settings_member("active_installation").find("manifest_sha256")->as_string());
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should keep the supported edition set up beside it") {
    given_the_game_is_set_up_from(given_an_extracted_folder("Legend of Mana"));
    open_launcher();
    given_the_next_dialog_is_answered([](QWidget* dialog) {
        dialog->findChild<QPushButton*>(GameFilesDialog::set_up_name("us"))->click();
    });
    press(ReadyPage::game_files_name);
    press("browseImageButton");

    press(ProblemPage::secondary_name);

    EXPECT_EQ(heading(), "Ready to play");
    const Json installations = settings_member("installations");
    ASSERT_NE(installations.find("us"), nullptr);
    ASSERT_NE(installations.find("us-modified"), nullptr);
    EXPECT_EQ(std::filesystem::path(installations.find("us")->find("data_path")->as_string()), profile / "Legend of Mana");
    EXPECT_TRUE(installations.find("us-modified")->find("modified")->as_bool(false));
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should start the game with its own save folder") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);

    press(ReadyPage::play_name);

    ASSERT_EQ(game_launches.size(), 1);
    EXPECT_EQ(game_launches.front().environment.value("LOM_CARD_ROOT"), shown(data_directory / "cards-us-modified"));
    EXPECT_EQ(game_launches.front().arguments, QStringList{shown(the_modified_installation() / DiscImporter::data_directory)});
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should list it under modified discs, which can't be set up again from there") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);
    bool listed = false;
    bool picked = false;
    bool can_set_up = true;
    bool can_remove = false;

    in_the_game_files_window([&](QDialog* dialog) {
        const auto* radio = dialog->findChild<QRadioButton*>(GameFilesDialog::radio_name("us-modified"));
        listed = radio != nullptr && radio->text() == "Play the North American version (NTSC-U), modified disc";
        picked = radio != nullptr && radio->isChecked();
        can_set_up = dialog->findChild<QPushButton*>(GameFilesDialog::set_up_name("us-modified")) != nullptr;
        can_remove = dialog->findChild<QPushButton*>(GameFilesDialog::remove_name("us-modified")) != nullptr;
    });

    EXPECT_TRUE(listed);
    EXPECT_TRUE(picked);
    EXPECT_FALSE(can_set_up);
    EXPECT_TRUE(can_remove);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should let only modified discs be removed") {
    given_both_discs_are_set_up();
    bool supported_removable = true;

    in_the_game_files_window([&](QDialog* dialog) {
        supported_removable = dialog->findChild<QPushButton*>(GameFilesDialog::remove_name("us")) != nullptr;
    });

    EXPECT_FALSE(supported_removable);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should ask before removing it, saying its saves are kept") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);
    const std::filesystem::path installation = the_modified_installation();

    remove_the_modified_disc_answering("No");

    ASSERT_FALSE(messages.empty());
    EXPECT_THAT(messages.back(), StartsWithText("This deletes its game files from\n" + shown(installation)));
    EXPECT_THAT(messages.back(), ContainsText("Its saves aren't deleted. They stay in\n" + shown(data_directory / "cards-us-modified")));
    EXPECT_EQ(heading(), "Ready to play");
    EXPECT_NE(settings_member("installations").find("us-modified"), nullptr);
    EXPECT_TRUE(disk::exists(installation / DiscImporter::receipt_file));
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should delete its files but keep its saves when it's removed") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);
    disk::create_directories(data_directory / "cards-us-modified");
    *disk::write(data_directory / "cards-us-modified" / "BASLUS-01013LOM") << "save";

    remove_the_modified_disc_answering("Yes");

    EXPECT_EQ(heading(), "Welcome");
    EXPECT_EQ(settings_member("installations").find("us-modified"), nullptr);
    EXPECT_FALSE(disk::exists(data_directory / "games" / "us-modified"));
    EXPECT_EQ(disk::file_size(data_directory / "cards-us-modified" / "BASLUS-01013LOM"), 4);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should play the edition it was made from once it's removed") {
    given_both_discs_are_set_up();

    remove_the_modified_disc_answering("Yes");

    EXPECT_EQ(heading(), "Ready to play");
    const Json active = settings_member("active_installation");
    EXPECT_EQ(active.find("release")->as_string(), "us");
    EXPECT_FALSE(active.find("modified") != nullptr && active.find("modified")->as_bool(false));
    EXPECT_EQ(std::filesystem::path(active.find("data_path")->as_string()), profile / "Legend of Mana");
    EXPECT_EQ(settings_member("installations").find("us-modified"), nullptr);
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should verify it against the files it was set up with") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);

    in_the_game_files_window([](QDialog* dialog) {
        dialog->findChild<QPushButton*>(GameFilesDialog::verify_name)->click();
    });

    EXPECT_EQ(heading(), "Ready to play");
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should notice when one of its files changes after it was set up") {
    open_launcher();
    press("browseImageButton");
    press(ProblemPage::secondary_name);
    *disk::write(the_modified_installation() / DiscImporter::data_directory / "BIN" / "MOD.BIN", std::ios::binary) << "xyz";

    in_the_game_files_window([](QDialog* dialog) {
        dialog->findChild<QPushButton*>(GameFilesDialog::verify_name)->click();
    });

    EXPECT_NE(heading(), "Ready to play");
    EXPECT_THAT(text_of(ProblemPage::details_name), ContainsText("BIN/MOD.BIN"));
}

LOM_SPEC(UseModifiedDiscSpecification, "Using a modified disc should refuse one whose game program has been changed") {
    std::vector<std::uint8_t> raw = DiscFixture::standard_disc().raw();
    const std::vector<std::uint8_t> program = SyntheticDisc::pattern(6000, 1);
    const auto found = std::search(raw.begin(), raw.end(), program.begin(), program.begin() + 64);
    ASSERT_NE(found, raw.end());
    found[100] ^= 1;
    SyntheticDisc::write(profile / "Patched program.bin", raw);
    disc_image_choice = shown(profile / "Patched program.bin");
    open_launcher();

    press("browseImageButton");

    EXPECT_EQ(heading(), "This disc's game program has been changed");
    EXPECT_THAT(text_of(ProblemPage::body_name), StartsWithText("Its SLUS_999.99 isn't the original"));
    EXPECT_THAT(text_of(ProblemPage::details_name), ContainsText("Files that differ from the supported edition (1):\n  SLUS_999.99"));
    EXPECT_NE(launcher().findChild<QPushButton*>(ProblemPage::secondary_name)->text(), "Use it anyway");
    EXPECT_EQ(files_under(data_directory / "games"), 0u);
}
