#include "FbxLoader.h"

#include <ufbx.h>

#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>

namespace siren::import
{
    namespace
    {
        // ufbx_scene must be freed with ufbx_free_scene; unique_ptr does that for us,
        // even when we throw halfway through.
        struct SceneDeleter
        {
            void operator()( ufbx_scene *scene ) const { ufbx_free_scene( scene ); }
        };
        using ScenePtr = std::unique_ptr<ufbx_scene, SceneDeleter>;

        ScenePtr openScene( const std::string &path )
        {
            ufbx_load_opts opts = {};
            // Convert whatever the artist used (Z up, centimetres, ...) to the engine's
            // convention: right-handed, Y up, 1 unit = 1 metre. This is the same convention
            // Ogre and Jolt use, so nothing downstream needs to convert again.
            opts.target_axes = ufbx_axes_right_handed_y_up;
            opts.target_unit_meters = 1.0;
            // Apply the conversion as a transform on the root node. We bake node transforms
            // into the vertices below, so the conversion ends up in the vertices too.
            opts.space_conversion = UFBX_SPACE_CONVERSION_TRANSFORM_ROOT;
            // Lighting needs normals. Some exports leave them out; ufbx can compute them.
            opts.generate_missing_normals = true;

            ufbx_error error;
            ufbx_scene *scene = ufbx_load_file( path.c_str(), &opts, &error );
            if( !scene )
            {
                char message[1024];
                ufbx_format_error( message, sizeof( message ), &error );
                throw std::runtime_error( "Could not read '" + path + "':\n" + message );
            }
            return ScenePtr( scene );
        }

        std::string materialName( const ufbx_node &node, const ufbx_mesh &mesh,
                                  uint32_t partIndex, const std::string &prefix )
        {
            // A mesh can be instanced by several nodes with different materials, so the
            // node's list wins over the mesh's list (see the NOTE in ufbx.h).
            const ufbx_material *material = nullptr;
            if( partIndex < node.materials.count )
                material = node.materials.data[partIndex];
            else if( partIndex < mesh.materials.count )
                material = mesh.materials.data[partIndex];

            std::string name = material && material->name.length > 0
                                   ? std::string( material->name.data, material->name.length )
                                   : std::string( "Default" );
            return prefix.empty() ? name : prefix + "/" + name;
        }

        float toFloat( ufbx_real value ) { return static_cast<float>( value ); }
    }  // namespace

    ImportedMesh loadFbx( const std::string &path, const LoadOptions &options )
    {
        ScenePtr scene = openScene( path );

        // Triangles are grouped by material name, across all nodes. One submesh per
        // material means one draw call per material, however many objects the file has.
        // (std::map keeps submeshes in a stable, sorted order between runs.)
        std::map<std::string, std::vector<Vertex>> trianglesByMaterial;
        ImportedMesh result;

        for( const ufbx_node *node : scene->nodes )
        {
            if( !node->mesh )
                continue;
            const ufbx_mesh &mesh = *node->mesh;

            // Bake the node's world transform into the vertices. Fine for static props and
            // levels. Skinned characters keep their bind pose instead (PR 4 / M2).
            const ufbx_matrix &toWorld = node->geometry_to_world;
            const ufbx_matrix normalToWorld = ufbx_matrix_for_normals( &toWorld );
            // A negative scale (mirrored object) turns triangles inside out, so we swap
            // the winding back to keep front faces counter-clockwise.
            const bool mirrored = ufbx_matrix_determinant( &toWorld ) < 0.0;

            if( mesh.vertex_uv.exists )
                result.hasUvs = true;

            // FBX faces can be quads or n-gons; ufbx splits each into triangles.
            std::vector<uint32_t> triIndices( mesh.max_face_triangles * 3 );

            for( const ufbx_mesh_part &part : mesh.material_parts )
            {
                if( part.num_triangles == 0 )
                    continue;
                std::vector<Vertex> &out = trianglesByMaterial[materialName(
                    *node, mesh, part.index, options.materialPrefix )];

                for( uint32_t faceIndex : part.face_indices )
                {
                    const ufbx_face face = mesh.faces.data[faceIndex];
                    const uint32_t numTris = ufbx_triangulate_face(
                        triIndices.data(), triIndices.size(), &mesh, face );

                    for( uint32_t t = 0; t < numTris; ++t )
                    {
                        const uint32_t corners[3] = { triIndices[t * 3 + 0],
                                                      triIndices[t * 3 + ( mirrored ? 2 : 1 )],
                                                      triIndices[t * 3 + ( mirrored ? 1 : 2 )] };
                        for( uint32_t index : corners )
                        {
                            const ufbx_vec3 p = ufbx_transform_position(
                                &toWorld, ufbx_get_vertex_vec3( &mesh.vertex_position, index ) );
                            ufbx_vec3 n = ufbx_transform_direction(
                                &normalToWorld, ufbx_get_vertex_vec3( &mesh.vertex_normal, index ) );
                            const ufbx_real len = std::sqrt( n.x * n.x + n.y * n.y + n.z * n.z );
                            if( len > 0.0 )
                            {
                                n.x /= len;
                                n.y /= len;
                                n.z /= len;
                            }

                            ufbx_vec2 uv = {};
                            if( mesh.vertex_uv.exists )
                                uv = ufbx_get_vertex_vec2( &mesh.vertex_uv, index );

                            // FBX puts v = 0 at the bottom of the texture, Ogre at the top.
                            out.push_back( { toFloat( p.x ), toFloat( p.y ), toFloat( p.z ),
                                             toFloat( n.x ), toFloat( n.y ), toFloat( n.z ),
                                             toFloat( uv.x ), 1.0f - toFloat( uv.y ) } );
                        }
                    }
                }
            }
        }

        if( trianglesByMaterial.empty() )
            throw std::runtime_error( "'" + path + "' has no triangle meshes" );

        // So far every triangle has its own 3 vertices. ufbx_generate_indices merges
        // identical vertices and gives us an index buffer, which is what the GPU wants:
        // a shared corner is then stored and transformed once.
        for( auto &[material, vertices] : trianglesByMaterial )
        {
            SubMesh sub;
            sub.material = material;
            sub.indices.resize( vertices.size() );

            ufbx_vertex_stream stream = { vertices.data(), vertices.size(), sizeof( Vertex ) };
            ufbx_error error;
            const size_t uniqueCount = ufbx_generate_indices(
                &stream, 1, sub.indices.data(), sub.indices.size(), nullptr, &error );
            if( error.type != UFBX_ERROR_NONE )
                throw std::runtime_error( "ufbx_generate_indices failed for " + material );

            // generate_indices compacts the unique vertices to the front of the array.
            vertices.resize( uniqueCount );
            sub.vertices = std::move( vertices );
            result.subMeshes.push_back( std::move( sub ) );
        }
        return result;
    }
}  // namespace siren::import
