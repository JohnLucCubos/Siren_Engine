#include "MaterialWriter.h"

#include <cstdio>
#include <format>
#include <fstream>
#include <set>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

namespace siren::import
{
    namespace
    {
        std::string jsonString( const std::string &text )
        {
            std::string out = "\"";
            for( char c : text )
            {
                if( c == '"' || c == '\\' )
                    out += '\\';
                out += c;
            }
            return out + "\"";
        }

        std::string f( float value ) { return std::format( "{}", value ); }

        /// True if the image has an alpha channel, read from the file header.
        /// PNG: colour type 4 (grey+alpha) or 6 (RGBA). TGA: 32 bits per pixel.
        bool hasAlphaChannel( const fs::path &file )
        {
            std::ifstream in( file, std::ios::binary );
            unsigned char header[26] = {};
            in.read( reinterpret_cast<char *>( header ), sizeof( header ) );
            const std::string ext = file.extension().string();
            if( in.gcount() >= 26 && header[1] == 'P' && header[2] == 'N' && header[3] == 'G' )
                return header[25] == 4 || header[25] == 6;
            if( in.gcount() >= 17 && ( ext == ".tga" || ext == ".TGA" ) )
                return header[16] == 32;
            return false;
        }

        /// Copies (or, for embedded textures, writes) one texture into outputDir.
        /// Returns the new file name, or "" if the texture can't be found.
        std::string exportTexture( const TextureRef &ref, const std::string &prefix,
                                   const fs::path &outputDir, std::set<std::string> &done )
        {
            if( ref.fileName.empty() )
                return {};
            if( !ref.valid() )
            {
                std::printf( "  warning: texture '%s' not found, skipping it\n", ref.fileName.c_str() );
                return {};
            }
            const std::string newName = prefix + "_" + ref.fileName;
            if( done.insert( newName ).second )  // each texture once, however many materials use it
            {
                const fs::path target = outputDir / newName;
                if( !ref.embedded.empty() )
                {
                    std::ofstream out( target, std::ios::binary );
                    out.write( reinterpret_cast<const char *>( ref.embedded.data() ),
                               static_cast<std::streamsize>( ref.embedded.size() ) );
                }
                else
                {
                    fs::copy_file( ref.sourcePath, target, fs::copy_options::overwrite_existing );
                }
            }
            return newName;
        }

        /// One "map" entry: "diffuse": { "value": ..., "texture": "...", "sampler": "..." }
        std::string mapEntry( const std::string &key, const std::string &value,
                              const std::string &texture )
        {
            std::string out = "            " + jsonString( key ) + ": { \"value\": " + value;
            if( !texture.empty() )
                out += ", \"texture\": " + jsonString( texture ) + ", \"sampler\": \"Siren/Textures\"";
            return out + " }";
        }
    }  // namespace

    void writeMaterials( const ImportedMesh &mesh, const std::string &name, const fs::path &outputDir )
    {
        std::set<std::string> exported;
        std::string json;
        // One sampler for all textures: trilinear + 8x anisotropic filtering, repeating UVs.
        json += "{\n    \"samplers\": {\n"
                "        \"Siren/Textures\": { \"min\": \"anisotropic\", \"mag\": \"anisotropic\","
                " \"mip\": \"anisotropic\", \"u\": \"wrap\", \"v\": \"wrap\", \"max_anisotropic\": 8 }\n"
                "    },\n    \"pbs\": {\n";

        for( size_t i = 0; i < mesh.materials.size(); ++i )
        {
            const ImportedMaterial &m = mesh.materials[i];
            const std::string diffuse = exportTexture( m.baseColorMap, name, outputDir, exported );
            const std::string normal = exportTexture( m.normalMap, name, outputDir, exported );
            const std::string rough = exportTexture( m.roughnessMap, name, outputDir, exported );
            const std::string metal = exportTexture( m.metalnessMap, name, outputDir, exported );

            std::vector<std::string> fields;
            fields.push_back( "            \"workflow\": \"metallic\"" );
            // Textures with an alpha channel are usually cut-outs (hair strands, lashes,
            // lace). Alpha testing drops pixels below 50% alpha: cheap, no sorting needed.
            if( !diffuse.empty() && hasAlphaChannel( outputDir / diffuse ) )
                fields.push_back( "            \"alpha_test\": [\"greater_equal\", 0.5]" );
            fields.push_back( mapEntry( "diffuse",
                                        "[" + f( m.baseColor[0] ) + ", " + f( m.baseColor[1] ) + ", " +
                                            f( m.baseColor[2] ) + "]",
                                        diffuse ) );
            if( !normal.empty() )
                fields.push_back( mapEntry( "normal", "1", normal ) );
            fields.push_back( mapEntry( "roughness", f( m.roughness ), rough ) );
            fields.push_back( mapEntry( "metalness", f( m.metalness ), metal ) );

            json += "        " + jsonString( m.name ) + ": {\n";
            for( size_t k = 0; k < fields.size(); ++k )
                json += fields[k] + ( k + 1 < fields.size() ? ",\n" : "\n" );
            json += std::string( "        }" ) + ( i + 1 < mesh.materials.size() ? ",\n" : "\n" );
        }
        json += "    }\n}\n";

        const fs::path path = outputDir / ( name + ".material.json" );
        std::ofstream out( path, std::ios::binary );
        out << json;
        if( !out )
            throw std::runtime_error( "Could not write '" + path.string() + "'" );
        std::printf( "Wrote %s (%zu materials, %zu textures)\n", path.string().c_str(),
                     mesh.materials.size(), exported.size() );
    }
}  // namespace siren::import
