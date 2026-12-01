#pragma once

#include "FbxLoader.h"

#include <filesystem>
#include <string>

namespace siren::import
{
    /// Writes <name>.material.json (Ogre-Next's Hlms PBS JSON format) into outputDir and
    /// copies every texture it uses next to it, renamed to "<name>_<file>" so two models
    /// with a "skin.png" don't overwrite each other. Ogre loads the JSON automatically
    /// when the engine adds the folder as an asset folder.
    void writeMaterials( const ImportedMesh &mesh, const std::string &name,
                         const std::filesystem::path &outputDir );
}  // namespace siren::import
