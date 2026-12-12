#include "../support/disc_fixture.h"
#include "../support/disk.h"
#include "../support/test_harness.h"
#include "lom/launcher/common/atomic_file.h"
#include "lom/launcher/common/json.h"
#include "lom/launcher/disc/disc_importer.h"
#include "lom/launcher/disc/file_manifest.h"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <string>

namespace {

using namespace lom::launcher;
using namespace lom::launcher::test;
using InstallStatus = DiscImporter::InstallResult::Status;
using IdentifyStatus = DiscImporter::Identification::Status;

constexpr std::size_t sha1_hex_length = 40;

/**
 * @brief Count entries in a directory tree.
 * @param path Directory.
 * @return Number of entries, or zero when absent.
 */
std::size_t entry_count(const std::filesystem::path& path) {
    return lom::launcher::test::disk::list(path, true).size();
}

class DiscImporterTest : public ::testing::Test {
  protected:
    /**
     * @brief Identify a BIN of the supported edition with a file added, as a translation patch might.
     * @return Its identification.
     */
    DiscImporter::Identification a_modified_disc() {
        SyntheticDisc translated = DiscFixture::standard_disc();
        translated.add("BIN/MOD.BIN", {1, 2, 3});
        SyntheticDisc::write(fixture.directory / "Translated.bin", translated.raw());
        return importer.identify(fixture.directory / "Translated.bin", Progress());
    }

    DiscFixture fixture = DiscFixture::create(TestHarness::instance().scratch_directory());
    std::filesystem::path games = fixture.directory / "games";
    DiscImporter importer{fixture.catalog};
    DiscImporter::Identification identification = importer.identify(fixture.cue, Progress());
};

TEST_F(DiscImporterTest, a_cancelled_install_leaves_nothing_behind) {
    std::atomic<bool> cancel{true};
    const auto result = importer.install(identification, fixture.manifest, games, Progress({}, &cancel));
    EXPECT_EQ(result.status, InstallStatus::Cancelled);
    EXPECT_EQ(entry_count(games / "us"), 0u);
    EXPECT_EQ(entry_count(games / DiscImporter::staging_directory), 0u);
}

TEST_F(DiscImporterTest, refuses_a_file_list_made_for_another_disc) {
    FileManifest other = fixture.manifest;
    other.parent_raw_sha1 = std::string(sha1_hex_length, 'f');
    const auto result = importer.install(identification, other, games, Progress());
    EXPECT_EQ(result.status, InstallStatus::NoManifest);
    EXPECT_EQ(entry_count(games / "us"), 0u);
}

TEST_F(DiscImporterTest, names_the_files_a_modified_disc_changed) {
    const DiscImporter::Identification modified = a_modified_disc();
    EXPECT_EQ(modified.status, IdentifyStatus::Modified);
    ASSERT_NE(modified.release, nullptr);
    EXPECT_EQ(modified.release->id, "us");
    EXPECT_EQ(modified.problems, std::vector<std::string>{"BIN/MOD.BIN"});
}

TEST_F(DiscImporterTest, refuses_a_modified_disc_whose_executable_isnt_the_editions) {
    FileManifest other = fixture.manifest;

    for (FileManifest::Entry& entry : other.entries) {
        if (entry.path == DiscFixture::executable) {
            entry.sha256 = std::string(64, '0');
        }
    }

    const auto result = importer.install(a_modified_disc(), other, games, Progress());
    EXPECT_EQ(result.status, InstallStatus::VerificationFailed);
    EXPECT_EQ(result.problems, std::vector<std::string>{DiscFixture::executable});
    EXPECT_EQ(entry_count(games / "us-modified"), 0u);
    EXPECT_EQ(entry_count(games / DiscImporter::staging_directory), 0u);
}

TEST_F(DiscImporterTest, keeps_a_modified_discs_file_list_only_while_it_is_unchanged) {
    const auto result = importer.install(a_modified_disc(), fixture.manifest, games, Progress());
    ASSERT_EQ(result.status, InstallStatus::Installed);
    FileManifest files;
    EXPECT_TRUE(DiscImporter::modified_files(result.installation, files));

    const std::filesystem::path list = result.installation.data_path.parent_path() / DiscImporter::modified_files_file;
    files.entries.pop_back();
    ASSERT_TRUE(AtomicFile::write(list, files.to_json().dump(true), nullptr));
    EXPECT_FALSE(DiscImporter::modified_files(result.installation, files));
}

TEST_F(DiscImporterTest, removes_a_modified_discs_files_and_the_folders_that_held_only_them) {
    const auto result = importer.install(a_modified_disc(), fixture.manifest, games, Progress());
    ASSERT_EQ(result.status, InstallStatus::Installed);
    std::string error;

    EXPECT_TRUE(DiscImporter::remove_modified(result.installation, error));
    EXPECT_FALSE(disk::exists(games / "us-modified"));
    EXPECT_TRUE(disk::exists(games));
}

TEST_F(DiscImporterTest, keeps_a_modified_discs_folders_that_hold_another_copy) {
    const auto first = importer.install(a_modified_disc(), fixture.manifest, games, Progress());
    const auto second = importer.install(a_modified_disc(), fixture.manifest, games, Progress());
    ASSERT_EQ(first.status, InstallStatus::Installed);
    ASSERT_EQ(second.status, InstallStatus::Installed);
    std::string error;

    EXPECT_TRUE(DiscImporter::remove_modified(first.installation, error));
    EXPECT_FALSE(disk::exists(first.installation.data_path.parent_path()));
    EXPECT_TRUE(disk::exists(second.installation.data_path / DiscFixture::executable));
}

TEST_F(DiscImporterTest, removes_nothing_that_isnt_a_modified_discs_copy) {
    const auto supported = importer.install(identification, fixture.manifest, games, Progress());
    ASSERT_EQ(supported.status, InstallStatus::Installed);
    Installation pretend = supported.installation;
    pretend.modified = true;
    std::string error;

    EXPECT_FALSE(DiscImporter::remove_modified(supported.installation, error));
    EXPECT_FALSE(DiscImporter::remove_modified(pretend, error));
    EXPECT_TRUE(disk::exists(supported.installation.data_path / DiscFixture::executable));
}
}
