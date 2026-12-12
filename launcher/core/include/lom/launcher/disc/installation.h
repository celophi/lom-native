#ifndef LOM_LAUNCHER_INSTALLATION_H
#define LOM_LAUNCHER_INSTALLATION_H

#include <filesystem>
#include <optional>
#include <string>

namespace lom::launcher {

class Json;

struct Installation {
    enum class Kind { Managed, External };

    static constexpr char modified_suffix[] = "-modified";

    Kind kind = Kind::Managed;
    std::filesystem::path data_path;
    std::string release_id;
    std::string manifest_sha256;
    std::string source_sha1;
    std::string installation_id;
    bool modified = false;

    /**
     * @brief Name the game disc this is set up as: its release, or for a modified disc its release with modified_suffix,
     *        so it's kept apart from the release's own disc, with its own saves.
     * @return The name settings keep it and its save folder under.
     */
    std::string key() const;

    /**
     * @brief Serialize for launcher settings.
     * @return JSON object.
     */
    Json to_json() const;

    /**
     * @brief Read a serialized installation.
     * @param value JSON object from to_json().
     * @return The installation, or nothing when incomplete.
     */
    static std::optional<Installation> from_json(const Json& value);
};

}

#endif
