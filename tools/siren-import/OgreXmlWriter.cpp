#include "OgreXmlWriter.h"

#include <format>
#include <fstream>
#include <stdexcept>

namespace siren::import
{
    namespace
    {
        // std::format prints the shortest text that reads back to the exact same float,
        // and always uses '.' as the decimal point whatever the PC's language settings are.
        std::string f( float value ) { return std::format( "{}", value ); }

        std::string escapeXml( const std::string &text )
        {
            std::string out;
            for( char c : text )
            {
                switch( c )
                {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                default: out += c;
                }
            }
            return out;
        }
    }  // namespace

    void writeMeshXml( const ImportedMesh &mesh, const std::string &path )
    {
        std::ofstream file( path );
        if( !file )
            throw std::runtime_error( "Could not write '" + path + "'" );

        file << "<mesh>\n  <submeshes>\n";
        for( const SubMesh &sub : mesh.subMeshes )
        {
            // 16-bit indices can only address 65,536 vertices; bigger submeshes need 32-bit.
            const bool use32Bit = sub.vertices.size() > 0xFFFF;
            file << "    <submesh material=\"" << escapeXml( sub.material )
                 << "\" usesharedvertices=\"false\" use32bitindexes=\""
                 << ( use32Bit ? "true" : "false" ) << "\" operationtype=\"triangle_list\">\n";

            file << "      <faces count=\"" << sub.indices.size() / 3 << "\">\n";
            for( size_t i = 0; i + 2 < sub.indices.size(); i += 3 )
            {
                file << "        <face v1=\"" << sub.indices[i] << "\" v2=\"" << sub.indices[i + 1]
                     << "\" v3=\"" << sub.indices[i + 2] << "\" />\n";
            }
            file << "      </faces>\n";

            // One interleaved buffer: position, normal, uv. OgreMeshTool adds tangents (-t)
            // and repacks the buffer for the GPU afterwards.
            file << "      <geometry vertexcount=\"" << sub.vertices.size() << "\">\n";
            file << "        <vertexbuffer positions=\"true\" normals=\"true\" texture_coords=\"1\""
                    " texture_coord_dimensions_0=\"float2\">\n";
            for( const Vertex &v : sub.vertices )
            {
                file << "          <vertex>\n"
                     << "            <position x=\"" << f( v.px ) << "\" y=\"" << f( v.py ) << "\" z=\"" << f( v.pz ) << "\" />\n"
                     << "            <normal x=\"" << f( v.nx ) << "\" y=\"" << f( v.ny ) << "\" z=\"" << f( v.nz ) << "\" />\n"
                     << "            <texcoord u=\"" << f( v.u ) << "\" v=\"" << f( v.v ) << "\" />\n"
                     << "          </vertex>\n";
            }
            file << "        </vertexbuffer>\n      </geometry>\n    </submesh>\n";
        }
        file << "  </submeshes>\n</mesh>\n";

        if( !file )
            throw std::runtime_error( "Error while writing '" + path + "'" );
    }
}  // namespace siren::import
