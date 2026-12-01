#pragma once

#include "FbxLoader.h"

#include <string>

namespace siren::import
{
    /// Writes Ogre's text mesh format (.mesh.xml). It is documented, readable, and
    /// OgreMeshTool turns it into the binary .mesh the engine loads. Writing XML keeps
    /// siren-import free of Ogre: no Ogre headers, DLLs or render system needed here.
    void writeMeshXml( const ImportedMesh &mesh, const std::string &path );
}  // namespace siren::import
