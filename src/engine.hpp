#ifndef _SA_ENGINE_
#define _SA_ENGINE_

#include "pchheader.hpp"

namespace engine
{
    struct build_selection
    {
        std::string build_id;      // Mounted into the container. Built for the image OS.
        std::string hpfs_build_id; // Runs hpfs on the host. Built for the host OS.
        bool is_legacy = false;    // Old-style hp.X image with the engine inside it. Both IDs stay empty.
    };

    int select_build(build_selection &selection, std::string &error_code, std::string_view image,
                     const std::string &engine_version, const std::string &engine_os);

    std::string build_dir(std::string_view build_id);

    std::string hpfs_path(const build_selection &selection);

} // namespace engine

#endif
