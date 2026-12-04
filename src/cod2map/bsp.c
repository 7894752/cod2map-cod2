#include "qbsp.h"
#include "../src/universal/assertive.h"
#include "../common/targetplatform.h"

typedef struct {
	const char	*name;
	const char	*description;
	int			( *handler )( int argc, const char **argv );
} bspOption_t;

qboolean	nodetail;
qboolean	fulldetail;
qboolean	onlyents;
qboolean	nowater;
qboolean	nofill;
qboolean	leaktest;
qboolean	verboseentities;
qboolean	noCurveBrushes;
qboolean	nosubdivide;
int			sweepSplit = 0;
int			testExpand = 0;
qboolean	byteSwapOnly = qfalse;
const TargetPlatformInfo	*sourcePlatform = NULL;
char		tempsource[1024];
float		blockSize = 1024;
int			brushMethod = 2;
qboolean	reorderTris = qtrue;

extern qboolean	debugPortals;
extern float	sampleScale;
extern float	subdivisions;
extern float	brushSmoothAngle;
extern float	curveSmoothAngle;
extern float	terrainSmoothAngle;

static void PrintUsage( void );

char		source[1024];
char		dest[1024];	// ByteSwapBspFile output path.
char		name[1024];
int			entity_num;

void	ProcessTerrainPatches( entity_t *entity );
void	OpenPolyFile( void );
void	ClosePolyFile( void );
void	BuildPortalsAndCells( bspbrush_t *brushes, tree_t *tree, qboolean leaked );
void	FilterStructuralBrushesIntoTree( entity_t *e, tree_t *tree );
void	FilterDetailBrushesIntoTree( entity_t *e, tree_t *tree );
void	EmitDrawSurfaces( entity_t *entity, tree_t *tree );
void	FilterCollisionSurfsIntoTree( entity_t *entity, tree_t *tree );
void	AddBrushNeighborBevels( entity_t *entity, tree_t *tree );
void	TestExpandBrushes( void );
void	TestTesselation( void );
int		VisMain( int argc, char **argv );
void	SetFileExtensionRoot( const char *root );
void	ConvertBSPFile( const char *srcName, const char *dstName, int littleEndian );
void	FS_InitToolFilesystem( const char *basePath, const char *gameDir, const char *baseGame );

#define SMOOTH_ANGLE_RADIANS_PER_DEGREE ( (float) ( Q_PI / 180.0 ) )
#define SMOOTH_ANGLE_COSINE_EPSILON 0.001f

/*
============
ProcessWorldModel

============
*/
void ProcessWorldModel( void ) {
	bspface_t	*faces;
	tree_t		*tree;
	qboolean	leaked;

	BeginModel();

	entities[0].firstDrawSurf = 0;
	OpenPolyFile();
	ProcessTerrainPatches( &entities[0] );
	PatchMapDrawSurfs( &entities[0] );

	faces = MakeStructuralBspFaceList( entities[0].brushes );
	tree = FaceBSP( faces );
	MakeTreePortals( tree );
	FilterStructuralBrushesIntoTree( &entities[0], tree );

	if ( FloodEntities( tree ) ) {
		FillOutside( tree->headnode );
		ClipSidesIntoTree( &entities[0], tree );

		faces = MakeVisibleBspFaceList( entities[0].brushes );
		FreeTree( tree );
		tree = FaceBSP( faces );
		MakeTreePortals( tree );
		FilterStructuralBrushesIntoTree( &entities[0], tree );
		leaked = qfalse;
	} else {
		_printf( "**********************\n" );
		_printf( "******* leaked *******\n" );
		_printf( "**********************\n" );
		LeakFile( tree );

		if ( leaktest ) {
			_printf( "--- MAP LEAKED, ABORTING LEAKTEST ---\n" );
			exit( 0 );
		}

		leaked = qtrue;
		ClipSidesIntoTree( &entities[0], tree );
	}

	ClosePolyFile();

	BuildPortalsAndCells( entities[0].brushes, tree, leaked );
	NumberClusters( tree );
	if ( !leaked ) {
		WritePortalFile( tree );
	}

	FloodAreas( tree );
	FilterDetailBrushesIntoTree( &entities[0], tree );

	if ( !nosubdivide ) {
		SubdivideDrawSurfs( &entities[0], tree );
	}

	AllocateLightmaps( &entities[0] );
	EmitDrawSurfaces( &entities[0], tree );
	FilterCollisionSurfsIntoTree( &entities[0], tree );
	AddBrushNeighborBevels( &entities[0], tree );

	EndModel( tree->headnode );
	FreeTree( tree );

	if ( testExpand ) {
		TestExpandBrushes();
	}
}

/*
============
ProcessSubModel

============
*/
void ProcessSubModel( void ) {
	entity_t	*entity;
	node_t		*node;
	bspbrush_t	*brush, *newBrush;
	tree_t		*tree;

	BeginModel();

	entity = &entities[entity_num];
	entity->firstDrawSurf = numMapDrawSurfs;

	ProcessTerrainPatches( entity );
	PatchMapDrawSurfs( entity );

	node = AllocNode();
	node->planenum = PLANENUM_LEAF;
	for ( brush = entity->brushes ; brush ; brush = brush->next ) {
		newBrush = CopyBrush( brush );
		newBrush->next = node->brushlist;
		node->brushlist = newBrush;
	}

	tree = AllocTree();
	tree->headnode = node;

	ClipSidesIntoTree( entity, tree );
	if ( !nosubdivide ) {
		SubdivideDrawSurfs( entity, tree );
	}
	AllocateLightmaps( entity );
	EmitDrawSurfaces( entity, tree );
	FilterCollisionSurfsIntoTree( entity, tree );
	AddBrushNeighborBevels( entity, tree );

	EndModel( node );
	FreeTree( tree );
}

/*
============
ProcessModels
============
*/
void ProcessModels( void ) {
	qboolean	oldVerbose;
	entity_t	*entity;

	oldVerbose = verbose;

	for ( entity_num = 0 ; entity_num < num_entities ; entity_num++ ) {
		entity = &entities[entity_num];

		if ( !entity->brushes && !entity->patches ) {
			continue;
		}

		qprintf( "############### model %i ###############\n", nummodels );
		if ( entity_num == 0 ) {
			ProcessWorldModel();
		} else {
			ProcessSubModel();
		}

		if ( !verboseentities ) {
			verbose = qfalse;
		}
	}

	verbose = oldVerbose;
}

/*
=============
Com_Error
=============
*/
void Com_Error( int code, const char *format, ... ) {
	va_list	argptr;
	char	msg[32768];

	va_start( argptr, format );
	vsprintf( msg, format, argptr );
	va_end( argptr );
	_printf( msg );
}

/*
================
Com_DPrintf

A Com_Printf that only shows up if the "developer" cvar is set
================
*/
void Com_DPrintf( const char *format, ... ) {
}

/*
=============
InitQ3MapFileSystem
=============
*/
void InitQ3MapFileSystem( void ) {
	FS_InitToolFilesystem( qdir, "", "" );
}

/*
============
Bspinfo
============
*/
void Bspinfo( int count, char **fileNames ) {
	int		i;
	int		size;
	FILE	*f;

	if ( count < 1 ) {
		_printf( "No files to dump info for.\n");
		return;
	}

	Swap_Init();

	for ( i = 0 ; i < count ; i++ ) {
		_printf( "---------------------\n" );
		StripExtension( fileNames[i] );
		SetFileExtensionRoot( "d3d" );
		strcpy( source, fileNames[i] );
		DefaultExtension( source, GetBspExtension() );
		f = fopen( source, "rb" );
		if ( f ) {
			size = Q_filelength( f );
			fclose( f );

			_printf( "%s: %i\n", source, size );
			LoadBSPFile( source );
			PrintBSPFileSizes( size );
			_printf( "---------------------\n" );
		} else {
			Error( "no bsp files with name '%s'\n", fileNames[i] );
		}
	}
}

#line 365
/*
============
OnlyEnts
============
*/
void OnlyEnts( void ) {
	char out[1024];

	sprintf( out, "%s%s", source, GetBspExtension() );
	LoadBSPFile( out );
	num_entities = 0;

	LoadMapFile( name );
	SetModelNumbers();
	SetCoronaCutoffs();

	UnparseEntitiesWithOrigins();

	assert( targetPlatform );
	WriteBSPFile( out, targetPlatform->littleEndian );
}

/*
=============
Q3MapFatalError
=============
*/
void Q3MapFatalError(const char *format, va_list args)
{
	vprintf(format, args);
	_printf("\r\n");
	exit(1);
}

/*
=============
SetQ3MapErrorHandler
=============
*/
void SetQ3MapErrorHandler(void) {
    SetErrorHandler(Q3MapFatalError);
}

/*
=============
ParseSmoothAngle
=============
*/
float ParseSmoothAngle( const char *value, const char *name ) {
	float angle;
	float threshold;

	angle = atof( value );
	if ( angle <= 0.0f ) {
		printf( "%s = 0\n", name );
		return 1.0f;
	}
	if ( angle >= 180.0f ) {
		printf( "%s = 180\n", name );
		return 1.0f;
	}

	printf( "%s = %g\n", name, angle );
	threshold = (float) cos( angle * SMOOTH_ANGLE_RADIANS_PER_DEGREE )
		- SMOOTH_ANGLE_COSINE_EPSILON;
	if ( 0.0f > threshold ) {
		return 0.0f;
	}
	return threshold;
}

void SetPcFileExtensions( void ) {
	SetFileExtensionRoot( "d3d" );
}
/*
=============
SetPlatformFileExtensions
=============
*/
void SetPlatformFileExtensions( void ) {
	assert( targetPlatform );

#line 449
	switch ( targetPlatform->platformId ) {
	case PLATFORM_XENON:
		SetFileExtensionRoot( "d3d" );
		break;
	case PLATFORM_PC:
		SetFileExtensionRoot( "d3d" );
		break;
	default:
		sanityCheckFail( "unhandled case" );
		break;
	}
}

/*
=============
ByteSwapBspFile
=============
*/
static int ByteSwapBspFile( const char *path ) {
	SetFileExtensionRoot( "d3d" );
	SetQdirFromPath( path );
	InitQ3MapFileSystem();

	strcpy( source, ExpandArg( path ) );
	StripExtension( source );
	strcat( source, GetBspExtension() );
	strcpy( dest, source );
	ReplaceDirectoryInPath( dest, sourcePlatform->dirName, targetPlatform->dirName );

	printf( "\nByte swapping: \n" );
	printf( "\t %s -> \n", source );
	printf( "\t %s \n", dest );
	ConvertBSPFile( source, dest, targetPlatform->littleEndian );
	return 0;
}

static int Option_OnlyEnts( int argc, const char **argv ) {
	_printf( "onlyents = true\n" );
	onlyents = qtrue;
	return 1;
}

static int Option_Verbose( int argc, const char **argv ) {
	verbose = qtrue;
	return 1;
}

static int Option_VerboseEntities( int argc, const char **argv ) {
	_printf( "verboseentities = true\n" );
	verboseentities = qtrue;
	return 1;
}

static int Option_NoWater( int argc, const char **argv ) {
	_printf( "nowater = true\n" );
	nowater = qtrue;
	return 1;
}

static int Option_NoCurves( int argc, const char **argv ) {
	_printf( "nocurves = true\n" );
	noCurveBrushes = qtrue;
	return 1;
}

static int Option_NoDetail( int argc, const char **argv ) {
	_printf( "nodetail = true\n" );
	nodetail = qtrue;
	return 1;
}

static int Option_FullDetail( int argc, const char **argv ) {
	_printf( "fulldetail = true\n" );
	fulldetail = qtrue;
	return 1;
}

static int Option_NoSubdivide( int argc, const char **argv ) {
	_printf( "nosubdivide = true\n" );
	nosubdivide = qtrue;
	return 1;
}

static int Option_LeakTest( int argc, const char **argv ) {
	_printf( "leaktest = true\n" );
	leaktest = qtrue;
	return 1;
}

static int Option_ExpandPlayer( int argc, const char **argv ) {
	_printf( "Writing expanded.map for player collision.\n" );
	testExpand = 1;
	return 1;
}

static int Option_ExpandBullet( int argc, const char **argv ) {
	_printf( "Writing expanded.map for bullet collision.\n" );
	testExpand = 2;
	return 1;
}

static int Option_DebugPortals( int argc, const char **argv ) {
	debugPortals = qtrue;
	return 1;
}

static int Option_NoReorderTris( int argc, const char **argv ) {
	reorderTris = qfalse;
	return 1;
}

static int Option_PcToXenon( int argc, const char **argv ) {
	byteSwapOnly = qtrue;
	sourcePlatform = GetPlatformInfo( PLATFORM_PC );
	targetPlatform = GetPlatformInfo( PLATFORM_XENON );
	return 1;
}

static int Option_XenonToPc( int argc, const char **argv ) {
	byteSwapOnly = qtrue;
	sourcePlatform = GetPlatformInfo( PLATFORM_XENON );
	targetPlatform = GetPlatformInfo( PLATFORM_PC );
	return 1;
}

static int Option_LoadFrom( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	strcpy( tempsource, argv[1] );
	return 2;
}

static int Option_BlockSize( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	blockSize = atof( argv[1] );
	if ( blockSize > 0 && blockSize <= 64 ) {
		blockSize = 64;
	}
	if ( blockSize <= 0 ) {
		blockSize = 0;
		_printf( "blocksize is disabled\n", blockSize );
	} else {
		_printf( "blocksize is %g units\n", blockSize );
	}
	return 2;
}

static int Option_SampleScale( int argc, const char **argv ) {
	float	scale;

	if ( argc < 2 ) {
		PrintUsage();
	}
	scale = atof( argv[1] );
	if ( scale <= 0 ) {
		Error( "sampleScale must be > 0" );
	}
	sampleScale = 1.0f / scale;
	_printf( "each lightmap sample will be scaled by %g\n", scale );
	return 2;
}

static int Option_BrushSmoothAngle( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	brushSmoothAngle = ParseSmoothAngle( argv[1], "brushSmoothAngle" );
	return 2;
}

static int Option_CurveSmoothAngle( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	curveSmoothAngle = ParseSmoothAngle( argv[1], "curveSmoothAngle" );
	return 2;
}

static int Option_TerrainSmoothAngle( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	terrainSmoothAngle = ParseSmoothAngle( argv[1], "terrainSmoothAngle" );
	return 2;
}

static int Option_Subdivisions( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	subdivisions = atof( argv[1] );
	if ( subdivisions < 0 ) {
		subdivisions = 0;
	}
	if ( subdivisions != 0 ) {
		_printf( "automatically subdividing everything to %g x %g units\n", subdivisions, subdivisions );
	} else {
		_printf( "automatic subdivision disabled\n" );
	}
	return 2;
}

static int Option_BrushMethod( int argc, const char **argv ) {
	struct {
		const char	*name;
		int			method;
	} methods[] = {
		{ "players", 2 },
		{ "bullets", 1 },
		{ "all", -1 },
		{ "none", 0 },
	};
	unsigned int	i;

	if ( argc < 2 ) {
		PrintUsage();
	}
	for ( i = 0 ; i < sizeof( methods ) / sizeof( methods[0] ) ; i++ ) {
		if ( !I_stricmp( argv[1], methods[i].name ) ) {
			brushMethod = methods[i].method;
			return 2;
		}
	}
	_printf( "Invalid brush method '%s'.  Valid methods are:\n", argv[1] );
	for ( i = 0 ; i < sizeof( methods ) / sizeof( methods[0] ) ; i++ ) {
		_printf( "  %s\n", methods[i].name );
	}
	exit( -1 );
	return 0;
}

static int Option_Platform( int argc, const char **argv ) {
	if ( argc < 2 ) {
		PrintUsage();
	}
	SetTargetPlatform( argv[1] );
	return 2;
}

static const bspOption_t options[] = {
	{ "-platform", "Required if not byteswapping; specifies target platform", Option_Platform },
	{ "-pcToXenon", "Converts a PC bsp into a Xenon bsp", Option_PcToXenon },
	{ "-xenonToPc", "Converts a Xenon bsp into a PC bsp", Option_XenonToPc },
	{ "-v", "Verbose; enables extra compilation messages", Option_Verbose },
	{ "-verboseEntities", "Includes verbose messages for submodels if '-v' is given", Option_VerboseEntities },
	{ "-onlyEnts", "Compile doesn't touch triggers, geometry, or lighting", Option_OnlyEnts },
	{ "-sampleScale", "Scales all lightmaps; 2 doubles pixel size, 0.5 halves it", Option_SampleScale },
	{ "-blockSize", "Grid size for regular BSP splits; 0 uses largest possible", Option_BlockSize },
	{ "-subdivisions", "Divides all geometry on a grid; only works for small maps", Option_Subdivisions },
	{ "-noSubdivide", "Ignores the 'tessSize' setting in all materials", Option_NoSubdivide },
	{ "-brushSmoothAngle", "Smooth lighting at brush edges at angles less than this", Option_BrushSmoothAngle },
	{ "-curveSmoothAngle", "Smooth lighting at curve edges at angles less than this", Option_CurveSmoothAngle },
	{ "-terrainSmoothAngle", "Smooth lighting at terrain edges at angles less than this", Option_TerrainSmoothAngle },
	{ "-loadFrom", "Reads this map instead, but still writes to <mapfile>", Option_LoadFrom },
	{ "-noWater", "Ignores all water brushes", Option_NoWater },
	{ "-noCurves", "Ignores all patch and terrain geometry", Option_NoCurves },
	{ "-noDetail", "Ignores all detail brushes", Option_NoDetail },
	{ "-fullDetail", "Turns all detail brushes into structural brushes", Option_FullDetail },
	{ "-leakTest", "Quits immediately if the map leaked", Option_LeakTest },
	{ "-brushMethod", "Brush optimization method (players/bullets/all/none)", Option_BrushMethod },
	{ "-expandPlayer", "Writes a map for Radiant to see player-to-brush collision", Option_ExpandPlayer },
	{ "-expandBullet", "Writes a map for Radiant to see bullet-to-brush collision", Option_ExpandBullet },
	{ "-debugPortals", "Writes a _portals.map showing portal/structural geometry", Option_DebugPortals },
	{ "-noReorderTris", "Disables reordering of optimized triangles for T&L cache", Option_NoReorderTris },
};

static void PrintUsage( void ) {
	unsigned int	i;

	_printf( "USAGE: cod2map [options] mapname, where options are 0 or more of the following.\n" );
	_printf( "Options ignore capitalization; it is only present in the list for clarity.\n" );
	for ( i = 0 ; i < sizeof( options ) / sizeof( options[0] ) ; i++ ) {
		_printf( "%-20s %s\n", options[i].name, options[i].description );
	}
	exit( -1 );
}

/*
=============
ParseOption
=============
*/
static int ParseOption( const char **argv, int argc ) {
	unsigned int	i;

	for ( i = 0 ; i < sizeof( options ) / sizeof( options[0] ) ; i++ ) {
		if ( !stricmp( argv[0], options[i].name ) ) {
			return options[i].handler( argc, argv );
		}
	}
	_printf( "\n\nUnknown argument '%s'\n\n", argv[0] );
	PrintUsage();
	return 0;
}

#line 796
/*
=============
ParseOptions
=============
*/
static void ParseOptions( int argc, const char **argv ) {
	int		argsUsed;

	while ( argc > 0 ) {
		argsUsed = ParseOption( argv, argc );
		sanityCheckMsg( argsUsed > 0, va( "%i:%s", argsUsed, argv[0] ) );
		argv += argsUsed;
		argc -= argsUsed;
	}
}

/*
============
main
============
*/
int main( int argc, char **argv ) {
	double	start, end;
	char	path[1024];

	_printf( "CoD2Map v1.1 (c) 2002 Id Software Inc. / Infinity Ward\n" );
	SetQ3MapErrorHandler();
	TestTesselation();

	if ( argc < 2 ) {
		PrintUsage();
	}

	if ( !strcmp( argv[1], "-info" ) ) {
		Bspinfo( argc - 2, argv + 2 );
		return 0;
	}

	if ( !strcmp( argv[1], "-vis" ) ) {
		VisMain( argc - 1, argv + 1 );
		return 0;
	}

	_printf( "---- cod2map ----\n" );

	tempsource[0] = 0;
	ParseOptions( argc - 2, argv + 1 );

	start = I_FloatTime();

	ThreadSetDefault();

	if ( byteSwapOnly ) {
		return ByteSwapBspFile( argv[argc - 1] );
	}

	if ( !CheckTargetPlatformSet() ) {
		return 0;
	}

	SetPlatformFileExtensions();
	SetQdirFromPath( argv[argc - 1] );
	InitQ3MapFileSystem();

	strcpy( source, ExpandArg( argv[argc - 1] ) );
	StripExtension( source );

	// delete portal and line files
	sprintf( path, "%s%s", source, GetPrtExtension() );
	remove( path );
	sprintf( path, "%s.lin", source );
	remove( path );

	strcpy( name, ExpandArg( argv[argc - 1] ) );
	if ( strcmp( name + strlen( name ) - 4, ".reg" ) ) {
		// if we are doing a full map, delete the last saved region map
		sprintf( path, "%s.reg", source );
		remove( path );

		DefaultExtension( name, ".map" );	// might be .reg
	}

	// if onlyents, just grab the entites and resave
	if ( onlyents ) {
		OnlyEnts();
		return 0;
	}

	// load original file
	if ( strlen( tempsource ) ) {
		LoadMapFile( tempsource );
	} else {
		LoadMapFile( name );
	}

	SetModelNumbers();
	SetCoronaCutoffs();

	BeginBSPFile();
	ProcessModels();
	EndBSPFile();

	end = I_FloatTime();
	_printf( "%5.0f seconds elapsed\n", end - start );

	return 0;
}
