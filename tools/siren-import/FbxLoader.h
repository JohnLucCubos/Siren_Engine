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

    /// A texture the material uses: a file on disk, or bytes embedded inside the FBX.
    struct TextureRef
    {
        std::string                sourcePath;  // where the file is, if it's a separate file
        std::string                fileName;    // file name only, e.g. "skin.png"
        std::vector<unsigned char> embedded;    // the image bytes, if the FBX contains them

        bool valid() const { return !sourcePath.empty() || !embedded.empty(); }
    };

    /// PBR (metallic/roughness) inputs of one material, as read from the FBX.
    /// Each value is multiplied by its texture when there is one.
    struct ImportedMaterial
    {
        std::string name;  // same name the submeshes use
        float       baseColor[3] = { 0.8f, 0.8f, 0.8f };
        float       roughness = 0.5f;
        float       metalness = 0.0f;
        TextureRef  baseColorMap, normalMap, roughnessMap, metalnessMap;
    };

    struct ImportedMesh
    {
        std::vector<SubMesh>          subMeshes;
        std::vector<ImportedMaterial> materials;  // one per distinct submesh material
        bool                          hasUvs = false;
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
