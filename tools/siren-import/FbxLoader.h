#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace siren::import
{
    /// One vertex as the engine wants it. Plain floats with no padding, so two vertices
    /// can be compared byte by byte when we remove duplicates.
    struct Vertex
    {
        float px, py, pz;  // position, metres, Y up
        float nx, ny, nz;  // normal, unit length
        float u, v;        // texture coordinates, Ogre convention (v = 0 at the top)
    };

    /// All triangles that share one material. Becomes one Ogre submesh (one draw call).
    struct SubMesh
    {
        std::string                material;
        std::vector<Vertex>        vertices;
        std::vector<std::uint32_t> indices;  // 3 per triangle, counter-clockwise front faces
    };

    struct ImportedMesh
    {
        std::vector<SubMesh> subMeshes;
        bool                 hasUvs = false;
    };

    struct LoadOptions
    {
        /// Prefix for material names, so "Metal" in two files does not clash in Ogre's
        /// global material list. Usually the output file name, e.g. "crate".
        std::string materialPrefix;
    };

    /// Reads an FBX file with ufbx and flattens every mesh in it into world space.
    /// Throws std::runtime_error with ufbx's message if the file can't be read.
    ImportedMesh loadFbx( const std::string &path, const LoadOptions &options );
}  // namespace siren::import
