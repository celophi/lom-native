#include "lom/launcher/disc/disc_importer.h"
#include "lom/launcher/common/files_provider.h"

#include "disc/file_digest.h"
#include "lom/launcher/common/atomic_file.h"
#include "lom/launcher/common/sha256.h"
#include "lom/launcher/disc/disc_image.h"
#include "lom/launcher/disc/file_manifest.h"
#include "lom/launcher/disc/iso9660_reader.h"
#include "lom/launcher/common/json.h"

#include <algorithm>
#include <cstdio>
#include <istream>
#include <ostream>
#include <set>
#include <system_error>

namespace lom::launcher {

namespace {
constexpr std::uint64_t space_margin_bytes = 64ull * 1024 * 1024;
constexpr char receipt_key_schema[] = "schema";
constexpr char receipt_key_release[] = "release";
constexpr char receipt_key_source_sha1[] = "source_sha1";
constexpr char receipt_key_source_layout[] = "source_layout";
constexpr char receipt_key_manifest[] = "manifest_sha256";
constexpr char receipt_key_extractor[] = "extractor_version";
constexpr char receipt_key_installation[] = "installation_id";
constexpr char receipt_key_created[] = "created_unix_seconds";
constexpr char receipt_key_verification[] = "verification";
constexpr char verification_raw_identity[] = "raw-identity";
constexpr char verification_file_contents[] = "file-contents";
constexpr char verification_modified[] = "modified";
constexpr char modified_generator[] = "lom-launcher, from a modified disc";

constexpr std::uint32_t installation_suffix_mask = 0xFFFFFF;

/**
 * @brief Create a unique, sortable installation identifier.
 * @param seconds Current Unix time.
 * @param random Random source for the suffix.
 * @return Identifier made of the UTC time in seconds and a random suffix.
 */
std::string new_installation_id(std::int64_t seconds, RandomProvider& random) {
    char suffix[8];
    std::snprintf(suffix, sizeof(suffix), "%06x", unsigned(random.next() & installation_suffix_mask));
    return std::to_string(seconds) + "-" + suffix;
}

/**
 * @brief Map an image open failure to an identification status.
 * @param status DiscImage status.
 * @return Identification status.
 */
DiscImporter::Identification::Status open_failure(DiscImage::Status status) {
    using Status = DiscImporter::Identification::Status;

    switch (status) {
    case DiscImage::Status::NotFound:
        return Status::NotFound;

    case DiscImage::Status::Unreadable:
        return Status::Unreadable;

    case DiscImage::Status::MissingTrackFile:
        return Status::MissingTrackFile;

    case DiscImage::Status::UnsupportedLayout:
        return Status::UnsupportedLayout;

    case DiscImage::Status::UnsupportedFormat:
        return Status::UnsupportedFormat;

    case DiscImage::Status::Malformed:
    case DiscImage::Status::Ok:
        break;
    }

    return Status::Malformed;
}

/**
 * @brief Remove a directory tree, ignoring errors.
 * @param path Directory to remove.
 */
void remove_quietly(const std::filesystem::path& path) {
    std::error_code code;
    files_provider().remove_all(path, code);
}

/**
 * @brief Add up the lengths of every file on a disc.
 * @param reader Disc file tree.
 * @return Bytes.
 */
std::uint64_t disc_bytes(const Iso9660Reader& reader) {
    std::uint64_t total = 0;

    for (const Iso9660Reader::File& file : reader.files()) {
        total += file.bytes;
    }

    return total;
}

/**
 * @brief Stream one of a disc's files through SHA-256, adding its bytes to CheckingImage progress.
 * @param image Open image.
 * @param file The file.
 * @param progress Progress sink and cancellation.
 * @param done Running byte count; advanced by the file's length.
 * @param total Total bytes being checked.
 * @param sha256 Receives the lowercase digest on Ok.
 * @param error Receives why on Unreadable.
 * @return Ok, Unreadable or Cancelled.
 */
FileDigestStatus disc_file_sha256(DiscImage& image, const Iso9660Reader::File& file, const Progress& progress, std::uint64_t& done, std::uint64_t total,
                                  std::string& sha256, std::string& error) {
    Sha256 hash;
    std::uint8_t sector[DiscImage::user_sector_bytes];
    std::uint32_t remaining = file.bytes;
    std::uint32_t lba = file.lba;

    while (remaining > 0) {
        if (progress.cancelled()) {
            return FileDigestStatus::Cancelled;
        }

        DiscImage::SectorKind kind = DiscImage::SectorKind::Mode2Form1;

        if (!image.read_user_data(lba, sector, &kind) || kind == DiscImage::SectorKind::Mode2Form2) {
            error = file.path + ": " + (kind == DiscImage::SectorKind::Mode2Form2 ? "unsupported Form 2 sector" : image.error());
            return FileDigestStatus::Unreadable;
        }

        const std::uint32_t take = remaining < DiscImage::user_sector_bytes ? remaining : DiscImage::user_sector_bytes;
        hash.update(sector, take);
        remaining -= take;
        done += take;
        lba++;
        progress.report(Progress::Stage::CheckingImage, done, total);
    }

    sha256 = hash.hex_digest();
    return FileDigestStatus::Ok;
}

/**
 * @brief Find the disc's files whose contents differ from a manifest's, among those of the same path and length.
 * @param image Open image.
 * @param reader Its file tree.
 * @param manifest Trusted manifest.
 * @param progress CheckingImage progress and cancellation.
 * @param changed Receives the paths of the files that differ.
 * @param error Receives why on Unreadable.
 * @return Ok, Unreadable or Cancelled.
 */
FileDigestStatus content_differences(DiscImage& image, const Iso9660Reader& reader, const FileManifest& manifest, const Progress& progress,
                                     std::vector<std::string>& changed, std::string& error) {
    std::vector<std::pair<const Iso9660Reader::File*, const FileManifest::Entry*>> compared;
    std::uint64_t total = 0;
    std::uint64_t done = 0;

    for (const Iso9660Reader::File& file : reader.files()) {
        const FileManifest::Entry* expected = manifest.find(file.path);

        if (expected != nullptr && expected->bytes == file.bytes) {
            compared.emplace_back(&file, expected);
            total += file.bytes;
        }
    }

    for (const auto& [file, expected] : compared) {
        std::string digest;
        const FileDigestStatus status = disc_file_sha256(image, *file, progress, done, total, digest, error);

        if (status != FileDigestStatus::Ok) {
            return status;
        }

        if (digest != expected->sha256) {
            changed.push_back(file->path);
        }
    }

    return FileDigestStatus::Ok;
}

/**
 * @brief Compare a disc's file list with a manifest by path and length.
 * @param reader Disc file tree.
 * @param manifest Trusted manifest.
 * @return Paths that are extra, missing or of a different length; empty when the lists match.
 */
std::vector<std::string> file_list_differences(const Iso9660Reader& reader, const FileManifest& manifest) {
    std::vector<std::string> differences;
    std::set<std::string> disc_paths;

    for (const Iso9660Reader::File& file : reader.files()) {
        disc_paths.insert(file.path);
        const FileManifest::Entry* expected = manifest.find(file.path);

        if (expected == nullptr || expected->bytes != file.bytes) {
            differences.push_back(file.path);
        }
    }

    for (const FileManifest::Entry& entry : manifest.entries) {
        if (disc_paths.count(entry.path) == 0) {
            differences.push_back(entry.path);
        }
    }

    return differences;
}

}

DiscImporter::DiscImporter(const ReleaseCatalog& catalog, const ClockProvider& clock, RandomProvider& random) : catalog_(catalog), clock_(clock), random_(random) {
}

DiscImporter::Identification DiscImporter::identify(const std::filesystem::path& selected, const Progress& progress) const {
    Identification result;
    result.selected = selected;
    DiscImage image;
    const DiscImage::Status opened = image.open(selected);

    if (opened != DiscImage::Status::Ok) {
        result.status = open_failure(opened);
        result.error = image.error();
        return result;
    }

    result.layout = image.layout();
    result.bytes = image.data_bytes();

    Iso9660Reader reader;
    const bool tree_readable = reader.read(image);

    if (tree_readable) {
        result.recognized = catalog_.by_executable(reader.boot_executable(image));
    }

    if (!image.hash_identity(progress, result.sha1)) {
        result.status = progress.cancelled() ? Identification::Status::Cancelled : Identification::Status::Unreadable;
        result.error = image.error();
        return result;
    }

    if (image.representation() == DiscImage::Representation::RawSectors) {
        result.release = catalog_.identify(result.layout, result.sha1, result.bytes);

        if (result.release != nullptr) {
            result.status = Identification::Status::Supported;
            return result;
        }

        if (!tree_readable) {
            result.status = Identification::Status::UnknownIdentity;
            return result;
        }
    }

    if (!tree_readable) {
        result.status = Identification::Status::Malformed;
        result.error = reader.error();
        return result;
    }

    if (result.recognized == nullptr) {
        result.status = Identification::Status::UnknownIdentity;
        return result;
    }

    FileManifest manifest;
    std::string manifest_error;

    if (result.recognized->manifest.empty() || !manifest.load(result.recognized->manifest, &manifest_error) || manifest.release_id != result.recognized->id ||
        manifest.parent_raw_sha1 != result.recognized->raw_sha1) {
        result.status = Identification::Status::NoTrustedFileList;
        result.error = manifest_error;
        return result;
    }

    result.problems = file_list_differences(reader, manifest);
    const FileDigestStatus checked = content_differences(image, reader, manifest, progress, result.problems, result.error);

    if (checked != FileDigestStatus::Ok) {
        result.status = checked == FileDigestStatus::Cancelled ? Identification::Status::Cancelled : Identification::Status::Unreadable;
        return result;
    }

    if (result.problems.empty()) {
        result.status = Identification::Status::Supported;
        result.basis = Identification::Basis::FileContents;
        result.release = result.recognized;
        return result;
    }

    std::sort(result.problems.begin(), result.problems.end());

    if (std::find(result.problems.begin(), result.problems.end(), result.recognized->executable) != result.problems.end() ||
        manifest.find(result.recognized->executable) == nullptr) {
        result.status = Identification::Status::ChangedExecutable;
        result.error = "the disc's " + result.recognized->executable + " isn't the supported edition's";
        return result;
    }

    result.status = Identification::Status::Modified;
    result.release = result.recognized;
    result.error = "the disc's files differ from the supported edition's";
    return result;
}

DiscImporter::InstallResult DiscImporter::install(const Identification& identification, const FileManifest& manifest, const std::filesystem::path& games_root,
                                                  const Progress& progress) const {
    InstallResult result;
    const ReleaseCatalog::Release* release = identification.release;
    const bool modified = identification.status == Identification::Status::Modified;

    if ((identification.status != Identification::Status::Supported && !modified) || release == nullptr || manifest.release_id != release->id ||
        manifest.parent_raw_sha1 != release->raw_sha1) {
        result.status = InstallResult::Status::NoManifest;
        result.error = "no trusted file manifest is available for this edition";
        return result;
    }

    std::error_code code;
    files_provider().create_directories(games_root, code);

    if (code) {
        result.status = InstallResult::Status::DestinationUnavailable;
        result.error = "cannot create " + games_root.u8string() + ": " + code.message();
        return result;
    }

    DiscImage image;

    if (image.open(identification.selected) != DiscImage::Status::Ok || image.data_bytes() != identification.bytes) {
        result.status = InstallResult::Status::SourceChanged;
        result.error = "the disc image changed after it was checked";
        return result;
    }

    Iso9660Reader reader;

    if (!reader.read(image)) {
        result.status = InstallResult::Status::ExtractionFailed;
        result.error = reader.error();
        return result;
    }

    if (!modified) {
        result.problems = file_list_differences(reader, manifest);

        if (!result.problems.empty()) {
            result.status = InstallResult::Status::ExtractionFailed;
            result.error = "the disc's file list does not match the trusted manifest";
            return result;
        }
    }

    const std::uint64_t total = modified ? disc_bytes(reader) : manifest.total_bytes();
    result.required_bytes = total + space_margin_bytes;
    const std::filesystem::space_info space = files_provider().space(games_root, code);

    if (!code && space.available < result.required_bytes) {
        result.status = InstallResult::Status::InsufficientSpace;
        result.error = "not enough free space";
        return result;
    }

    const std::string installation_id = new_installation_id(clock_.now_unix_seconds(), random_);
    const std::filesystem::path staging = games_root / staging_directory / installation_id;
    const std::filesystem::path staging_data = staging / data_directory;
    files_provider().create_directories(staging_data, code);

    if (code) {
        result.status = InstallResult::Status::DestinationUnavailable;
        result.error = "cannot create " + staging_data.u8string() + ": " + code.message();
        return result;
    }

    std::uint64_t written = 0;
    std::uint8_t sector[DiscImage::user_sector_bytes];

    for (const Iso9660Reader::File& file : reader.files()) {
        const std::filesystem::path output = staging_data / std::filesystem::u8path(file.path);
        files_provider().create_directories(output.parent_path(), code);
        auto out_file = files_provider().open_write(output, std::ios::binary | std::ios::trunc);
        std::ostream& out = *out_file;

        if (code || !out) {
            remove_quietly(staging);
            result.status = InstallResult::Status::DestinationUnavailable;
            result.error = "cannot write " + output.u8string();
            return result;
        }

        std::uint32_t remaining = file.bytes;
        std::uint32_t lba = file.lba;

        while (remaining > 0) {
            if (progress.cancelled()) {
                out_file.reset();
                remove_quietly(staging);
                result.status = InstallResult::Status::Cancelled;
                return result;
            }

            DiscImage::SectorKind kind = DiscImage::SectorKind::Mode2Form1;

            if (!image.read_user_data(lba, sector, &kind) || kind == DiscImage::SectorKind::Mode2Form2) {
                out_file.reset();
                remove_quietly(staging);
                result.status = InstallResult::Status::ExtractionFailed;
                result.error = file.path + ": " + (kind == DiscImage::SectorKind::Mode2Form2 ? "unsupported Form 2 sector" : image.error());
                return result;
            }

            const std::uint32_t take = remaining < DiscImage::user_sector_bytes ? remaining : DiscImage::user_sector_bytes;
            out.write(reinterpret_cast<const char*>(sector), take);
            remaining -= take;
            written += take;
            lba++;
            progress.report(Progress::Stage::Extracting, written, total);
        }

        out.flush();
        const bool saved = static_cast<bool>(out);
        out_file.reset();

        if (!saved) {
            remove_quietly(staging);
            result.status = InstallResult::Status::DestinationUnavailable;
            result.error = "cannot write " + output.u8string() + " (the disk may be full)";
            return result;
        }
    }

    if (!image.unchanged_since_open()) {
        remove_quietly(staging);
        result.status = InstallResult::Status::SourceChanged;
        result.error = "the disc image changed during extraction";
        return result;
    }

    std::uint64_t verified = 0;
    FileManifest files;

    if (modified) {
        files.release_id = release->id;
        files.parent_raw_sha1 = identification.sha1;
        files.generator = modified_generator;

        for (const Iso9660Reader::File& file : reader.files()) {
            std::string digest;
            const FileDigestStatus status =
                sha256_file(staging_data / std::filesystem::u8path(file.path), progress, Progress::Stage::VerifyingFiles, verified, total, digest);

            if (status == FileDigestStatus::Cancelled) {
                remove_quietly(staging);
                result.status = InstallResult::Status::Cancelled;
                return result;
            }

            if (status != FileDigestStatus::Ok) {
                result.problems.push_back(file.path);
            }

            files.entries.push_back({file.path, file.bytes, digest});
        }

        files.sort_entries();
        const FileManifest::Entry* executable = files.find(release->executable);
        const FileManifest::Entry* original = manifest.find(release->executable);

        if (executable == nullptr || original == nullptr || executable->sha256 != original->sha256) {
            result.problems.push_back(release->executable);
        }
    } else {
        for (const FileManifest::Entry& entry : manifest.entries) {
            std::string digest;
            const FileDigestStatus status =
                sha256_file(staging_data / std::filesystem::u8path(entry.path), progress, Progress::Stage::VerifyingFiles, verified, total, digest);

            if (status == FileDigestStatus::Cancelled) {
                remove_quietly(staging);
                result.status = InstallResult::Status::Cancelled;
                return result;
            }

            if (status != FileDigestStatus::Ok || digest != entry.sha256) {
                result.problems.push_back(entry.path);
            }
        }
    }

    if (!result.problems.empty()) {
        remove_quietly(staging);
        result.status = InstallResult::Status::VerificationFailed;
        result.error = modified ? "the disc's files changed while they were copied, or its executable isn't the supported edition's"
                                : "extracted files do not match the trusted manifest";
        return result;
    }

    const FileManifest& kept = modified ? files : manifest;
    std::string write_error;

    if (modified && !AtomicFile::write(staging / modified_files_file, files.to_json().dump(true), &write_error)) {
        remove_quietly(staging);
        result.status = InstallResult::Status::DestinationUnavailable;
        result.error = write_error;
        return result;
    }

    Json receipt;
    receipt[receipt_key_schema] = extractor_version;
    receipt[receipt_key_release] = release->id;
    receipt[receipt_key_source_sha1] = identification.sha1;
    receipt[receipt_key_source_layout] = identification.layout;
    receipt[receipt_key_manifest] = kept.aggregate_sha256();
    receipt[receipt_key_extractor] = extractor_version;
    receipt[receipt_key_verification] = modified                                                      ? verification_modified
                                        : identification.basis == Identification::Basis::FileContents ? verification_file_contents
                                                                                                      : verification_raw_identity;
    receipt[receipt_key_installation] = installation_id;
    receipt[receipt_key_created] = clock_.now_unix_seconds();

    if (!AtomicFile::write(staging / receipt_file, receipt.dump(true), &write_error)) {
        remove_quietly(staging);
        result.status = InstallResult::Status::DestinationUnavailable;
        result.error = write_error;
        return result;
    }

    const std::filesystem::path release_directory =
        modified ? games_root / (release->id + Installation::modified_suffix) / identification.sha1 : games_root / release->id / release->raw_sha1;
    const std::filesystem::path final_directory = release_directory / installation_id;
    files_provider().create_directories(release_directory, code);

    if (!code) {
        files_provider().rename(staging, final_directory, code);
    }

    if (code) {
        remove_quietly(staging);
        result.status = InstallResult::Status::DestinationUnavailable;
        result.error = "cannot publish the installation: " + code.message();
        return result;
    }

    files_provider().remove(games_root / staging_directory, code);
    result.status = InstallResult::Status::Installed;
    result.installation.kind = Installation::Kind::Managed;
    result.installation.data_path = final_directory / data_directory;
    result.installation.release_id = release->id;
    result.installation.manifest_sha256 = kept.aggregate_sha256();
    result.installation.source_sha1 = identification.sha1;
    result.installation.installation_id = installation_id;
    result.installation.modified = modified;
    result.snapshot = FileSnapshot::capture(result.installation.data_path, kept);
    return result;
}

void DiscImporter::remove_stale_staging(const std::filesystem::path& games_root) {
    remove_quietly(games_root / staging_directory);
}

bool DiscImporter::modified_files(const Installation& installation, FileManifest& manifest) {
    return installation.modified && manifest.load(installation.data_path.parent_path() / modified_files_file, nullptr) &&
           manifest.release_id == installation.release_id && manifest.parent_raw_sha1 == installation.source_sha1 &&
           manifest.aggregate_sha256() == installation.manifest_sha256;
}

bool DiscImporter::remove_modified(const Installation& installation, std::string& error) {
    const std::filesystem::path folder = installation.data_path.parent_path();
    const std::filesystem::path disc = folder.parent_path();
    const std::filesystem::path edition = disc.parent_path();
    std::error_code code;

    if (!installation.modified || installation.kind != Installation::Kind::Managed || installation.data_path.filename() != data_directory ||
        disc.filename() != installation.source_sha1 || edition.filename() != installation.key() || !files_provider().exists(folder / receipt_file, code)) {
        error = "it isn't a modified disc's copy";
        return false;
    }

    files_provider().remove_all(folder, code);

    if (code) {
        error = code.message();
        return false;
    }

    files_provider().remove(disc, code);
    files_provider().remove(edition, code);
    return true;
}

std::uint64_t DiscImporter::required_space(const FileManifest& manifest) {
    return manifest.total_bytes() + space_margin_bytes;
}

}
