// siren-import: converts an FBX file into an Ogre-Next v2 .mesh, offline.
//
//   siren-import <input.fbx> <output-folder> [--name <name>] [--meshtool <OgreMeshTool.exe>] [--keep-xml]
//
// Pipeline:
//   1. ufbx reads the FBX            (FbxLoader.cpp)
//   2. we write <name>.mesh.xml      (OgreXmlWriter.cpp)
//   3. OgreMeshTool turns it into <name>.mesh, adding tangents and packing it for the GPU
//   4. the XML is deleted unless --keep-xml is passed (handy for checking what we wrote)
//   5. we write <name>.material.json and copy its textures next to it (MaterialWriter.cpp)
//
// Why offline: parsing FBX is slow and FBX files are big. The game only ever loads the small,
// GPU-ready .mesh, and the FBX code never ships inside the game.

#include "FbxLoader.h"
#include "MaterialWriter.h"
#include "OgreXmlWriter.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string>

#ifdef _WIN32
#    define WIN32_LEAN_AND_MEAN
#    define NOMINMAX
#    include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace siren::import;

namespace
{
    struct Args
    {
        fs::path    input;
        fs::path    outputDir;
        std::string name;  // defaults to the input file name without extension
        fs::path    meshTool;
        bool        keepXml = false;
    };

    void printUsage()
    {
        std::puts( "Usage: siren-import <input.fbx> <output-folder> [--name <name>]"
                   " [--meshtool <OgreMeshTool.exe>] [--keep-xml]" );
    }

    bool parseArgs( int argc, char **argv, Args &args )
    {
#ifdef SIREN_OGRE_MESHTOOL
        args.meshTool = SIREN_OGRE_MESHTOOL;
#endif
        int positional = 0;
        for( int i = 1; i < argc; ++i )
        {
            const std::string arg = argv[i];
            if( arg == "--name" && i + 1 < argc )
                args.name = argv[++i];
            else if( arg == "--meshtool" && i + 1 < argc )
                args.meshTool = argv[++i];
            else if( arg == "--keep-xml" )
                args.keepXml = true;
            else if( arg.starts_with( "--" ) )
                return false;
            else if( positional == 0 )
            {
                args.input = arg;
                ++positional;
            }
            else if( positional == 1 )
            {
                args.outputDir = arg;
                ++positional;
            }
            else
                return false;
        }
        if( positional != 2 )
            return false;
        if( args.name.empty() )
            args.name = args.input.stem().string();
        return true;
    }

    /// Runs OgreMeshTool on the XML. The flags:
    ///   -v2       write the v2 mesh format (what Ogre-Next's Item class renders)
    ///   -t -ts 4  generate tangents, needed for normal maps (4th component = handedness)
    ///   -O qs     q: store normal+tangent as one quaternion (QTangent), less GPU memory
    ///             s: also make a position-only copy for fast shadow map rendering
    ///   -e        skip edge lists; they are for stencil shadows, which Ogre-Next doesn't use
    /// We keep positions and UVs as full floats (no 'p'/'u' in -O): half floats lose
    /// precision on large meshes such as level geometry.
    void runMeshTool( const fs::path &meshTool, const fs::path &xml, const fs::path &mesh )
    {
        if( meshTool.empty() || !fs::exists( meshTool ) )
        {
            throw std::runtime_error( "OgreMeshTool not found ('" + meshTool.string() +
                                      "'). Pass --meshtool <path to OgreMeshTool.exe>." );
        }
        const std::string command = "\"" + meshTool.string() + "\" -v2 -e -t -ts 4 -O qs \"" +
                                    xml.string() + "\" \"" + mesh.string() + "\"";
        // cmd.exe strips the first and last quote of a command line, so the whole command
        // gets one extra pair of quotes. Without it, paths with spaces break.
        std::printf( "Running: %s\n", command.c_str() );
        std::fflush( stdout );
#ifdef _WIN32
        const int exitCode = std::system( ( "\"" + command + "\"" ).c_str() );
#else
        const int exitCode = std::system( command.c_str() );
#endif
        if( exitCode != 0 || !fs::exists( mesh ) )
        {
            throw std::runtime_error( "OgreMeshTool failed (exit code " + std::to_string( exitCode ) +
                                      "). Its output above says why." );
        }
    }
}  // namespace

int main( int argc, char **argv )
{
#ifdef _WIN32
    // FBX names are UTF-8 (e.g. Japanese material names). The Windows console assumes an
    // older code page by default and prints them as garbage, so switch it to UTF-8.
    // This only affects printing; the names written to the .mesh were already correct.
    SetConsoleOutputCP( CP_UTF8 );
#endif

    Args args;
    if( !parseArgs( argc, argv, args ) )
    {
        printUsage();
        return 2;
    }

    try
    {
        // Absolute paths, because OgreMeshTool changes its working folder to its own exe folder.
        fs::create_directories( args.outputDir );
        const fs::path outDir = fs::absolute( args.outputDir );
        const fs::path xmlPath = outDir / ( args.name + ".mesh.xml" );
        const fs::path meshPath = outDir / ( args.name + ".mesh" );

        std::printf( "Reading %s\n", args.input.string().c_str() );
        const ImportedMesh mesh = loadFbx( args.input.string(), { .materialPrefix = args.name } );

        size_t vertexCount = 0, triangleCount = 0;
        for( const SubMesh &sub : mesh.subMeshes )
        {
            std::printf( "  submesh '%s': %zu vertices, %zu triangles\n", sub.material.c_str(),
                         sub.vertices.size(), sub.indices.size() / 3 );
            vertexCount += sub.vertices.size();
            triangleCount += sub.indices.size() / 3;
        }
        std::printf( "  total: %zu submeshes, %zu vertices, %zu triangles\n", mesh.subMeshes.size(),
                     vertexCount, triangleCount );
        if( !mesh.hasUvs )
            std::puts( "  warning: no UVs in this file, so textures and normal maps won't map." );

        writeMeshXml( mesh, xmlPath.string() );
        runMeshTool( args.meshTool, xmlPath, meshPath );
        if( !args.keepXml )
            fs::remove( xmlPath );

        std::printf( "Wrote %s\n", meshPath.string().c_str() );
        writeMaterials( mesh, args.name, outDir );
        return 0;
    }
    catch( const std::exception &e )
    {
        std::fprintf( stderr, "siren-import: %s\n", e.what() );
        return 1;
    }
}
