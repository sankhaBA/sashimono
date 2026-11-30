#include "engine.hpp"
#include "conf.hpp"
#include "util/util.hpp"

namespace engine
{
    constexpr const char *HP_BUILDS_DIR = "/var/lib/sashimono/hp-builds";
    constexpr const char *READY_FILE = "/var/lib/sashimono/engine/ready.json";
    constexpr const char *LEGACY_TAG_PREFIX = "hp.";
    constexpr const char *IMAGE_SETTINGS_SEPARATOR = "--";
    constexpr const char *CONTRACT_SETTING = "contract";

    // Returned in create_error. mb-xrpl passes them to the tenant in acquireError.
    constexpr const char *ENGINE_NOT_READY = "engine_not_ready";
    constexpr const char *ENGINE_VERSION_REQUIRED = "engine_version_required";
    constexpr const char *ENGINE_VERSION_UNAVAILABLE = "engine_version_unavailable";
    constexpr const char *ENGINE_OS_UNKNOWN = "engine_os_unknown";
    constexpr const char *LEGACY_IMAGE_REJECTED = "legacy_image_rejected";

    /**
     * Returns the tag of an image name, or an empty string. Uses the same rule as hp::strip_image_settings:
     * the tag follows the last ':', unless that ':' is part of a registry address before the last '/'.
     */
    std::string_view image_tag(std::string_view image)
    {
        const size_t last_slash = image.rfind('/');
        const size_t tag_colon = image.rfind(':');
        if (tag_colon == std::string_view::npos || (last_slash != std::string_view::npos && tag_colon < last_slash))
            return {};
        return image.substr(tag_colon + 1);
    }

    /**
     * Splits a tag into its version part and its settings: "ubt.20.04--contract--true" gives
     * ["ubt.20.04", "contract", "true"].
     */
    std::vector<std::string_view> split_tag(std::string_view tag)
    {
        const size_t separator_len = std::string_view(IMAGE_SETTINGS_SEPARATOR).size();
        std::vector<std::string_view> parts;
        size_t start = 0, pos;
        while ((pos = tag.find(IMAGE_SETTINGS_SEPARATOR, start)) != std::string_view::npos)
        {
            parts.push_back(tag.substr(start, pos - start));
            start = pos + separator_len;
        }
        parts.push_back(tag.substr(start));
        return parts;
    }

    /**
     * Mirrors user-install.sh: without settings the container runs HotPocket. With settings it runs
     * the image's own command, unless the "contract" setting is "true". Keep both in sync.
     */
    bool runs_contract(const std::vector<std::string_view> &tag_parts)
    {
        if (tag_parts.size() == 1)
            return true;
        for (size_t i = 1; i + 1 < tag_parts.size(); i += 2)
        {
            if (tag_parts[i] == CONTRACT_SETTING)
                return tag_parts[i + 1] == "true";
        }
        return false;
    }

    /**
     * Reads the OS from the version part of a tag: "ubt.24.04-njs.20" gives "ubt24". Empty if absent.
     */
    std::string os_from_tag(std::string_view tag_version)
    {
        static const std::regex OS_TOKEN(R"((^|-)ubt\.(\d\d)\.04(-|$))");
        const std::string version(tag_version);
        std::smatch match;
        return std::regex_search(version, match, OS_TOKEN) ? "ubt" + match[2].str() : "";
    }

    /**
     * Build IDs are joined into a shell command, so only plain folder names are accepted.
     */
    bool is_valid_build_id(const std::string &build_id)
    {
        static const std::regex BUILD_ID(R"(^[A-Za-z0-9][A-Za-z0-9._-]*$)");
        return std::regex_match(build_id, BUILD_ID);
    }

    int read_ready_file(jsoncons::ojson &ready)
    {
        const int fd = open(READY_FILE, O_RDONLY | O_CLOEXEC);
        if (fd == -1)
            return -1;
        const int res = util::read_json_file(fd, ready);
        close(fd);
        return res;
    }

    /**
     * Picks the builds of a requested version from ready.json.
     * @return 0 on success and -1 with error_code set on failure.
     */
    int pick_from_ready(build_selection &selection, std::string &error_code, const jsoncons::ojson &ready,
                        const std::vector<std::string_view> &tag_parts, const std::string &engine_version, const std::string &engine_os)
    {
        if (!ready.get_value_or<bool>("ready", false))
        {
            error_code = ENGINE_NOT_READY;
            return -1;
        }

        const std::string host_os = ready.at("host_os").as<std::string>();
        std::string version = engine_version;
        std::string image_os = os_from_tag(tag_parts[0]);
        if (image_os.empty())
            image_os = engine_os;

        if (version.empty())
        {
            // An image that doesn't run HotPocket only needs hpfs, so it gets the host's latest build.
            if (runs_contract(tag_parts))
            {
                error_code = ENGINE_VERSION_REQUIRED;
                return -1;
            }
            version = ready.at("advertised").at(0).as<std::string>();
            image_os = host_os;
        }

        if (image_os.empty())
        {
            error_code = ENGINE_OS_UNKNOWN;
            return -1;
        }

        const jsoncons::ojson &versions = ready.at("versions");
        if (!versions.contains(version) || !versions.at(version).contains(image_os) || !versions.at(version).contains(host_os))
        {
            error_code = ENGINE_VERSION_UNAVAILABLE;
            return -1;
        }
        selection.build_id = versions.at(version).at(image_os).as<std::string>();
        selection.hpfs_build_id = versions.at(version).at(host_os).as<std::string>();
        return 0;
    }

    /**
     * Chooses the engine builds for a new instance. Runs before any user or container is created.
     * @param selection The chosen builds.
     * @param error_code Set to one of the engine error codes on failure.
     * @param image The image name exactly as the tenant sent it, settings included.
     * @param engine_version Requested engine version, or empty.
     * @param engine_os Image OS from the lease, used only when the tag doesn't name one.
     * @return 0 on success and -1 on error.
     */
    int select_build(build_selection &selection, std::string &error_code, std::string_view image,
                     const std::string &engine_version, const std::string &engine_os)
    {
        selection = {};
        const std::vector<std::string_view> tag_parts = split_tag(image_tag(image));
        jsoncons::ojson ready;
        const bool has_ready = read_ready_file(ready) == 0;

        try
        {
            // Old-style tags keep the engine inside the image until the network's cut-over date.
            if (tag_parts[0].rfind(LEGACY_TAG_PREFIX, 0) == 0)
            {
                if (has_ready && !ready.get_value_or<bool>("legacy_images_allowed", true))
                {
                    error_code = LEGACY_IMAGE_REJECTED;
                    return -1;
                }
                selection.is_legacy = true;
                return 0;
            }

            if (!has_ready)
            {
                error_code = ENGINE_NOT_READY;
                return -1;
            }

            if (pick_from_ready(selection, error_code, ready, tag_parts, engine_version, engine_os) == -1)
                return -1;
        }
        catch (const std::exception &e)
        {
            LOG_ERROR << "Invalid engine ready file " << READY_FILE << ": " << e.what();
            error_code = ENGINE_NOT_READY;
            return -1;
        }

        if (!is_valid_build_id(selection.build_id) || !is_valid_build_id(selection.hpfs_build_id))
        {
            LOG_ERROR << "Invalid build ID in " << READY_FILE << ": '" << selection.build_id << "', '" << selection.hpfs_build_id << "'";
            selection = {};
            error_code = ENGINE_NOT_READY;
            return -1;
        }

        // ready.json changes every hour, so confirm the folders exist right now.
        if (!util::is_dir_exists(build_dir(selection.build_id)) || !util::is_dir_exists(build_dir(selection.hpfs_build_id)))
        {
            selection = {};
            error_code = ENGINE_VERSION_UNAVAILABLE;
            return -1;
        }
        return 0;
    }

    std::string build_dir(std::string_view build_id)
    {
        return std::string(HP_BUILDS_DIR).append("/").append(build_id);
    }

    /**
     * The hpfs binary an instance's systemd units run. Legacy instances use the shared link that
     * hp-build.sh maintains. Everything else is pinned to its own build.
     */
    std::string hpfs_path(const build_selection &selection)
    {
        return selection.is_legacy ? conf::ctx.exe_dir + "/hpfs" : build_dir(selection.hpfs_build_id) + "/hpfs";
    }

} // namespace engine
