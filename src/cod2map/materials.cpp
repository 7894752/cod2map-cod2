#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/qcommon/qfiles.h"
#include "shaders.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "../src/universal/surfaceflags.h"
#include "../common/targetplatform.h"
#include "../src/universal/com_math.h"
#define	MAX_SHADER_INFO		4096

typedef struct materialFile_s {
	const char		*name;
	const char		*refImage;
	unsigned short	sortKey;
	unsigned short	textureCount;
	unsigned char	gameFlags;
	unsigned char	pad13[3];
	float			maxDeformMove;
	unsigned char	pad20[2];
	unsigned short	toolFlags;
	int				stateBitsCount;
	unsigned short	width;
	unsigned short	height;
	float			tessSize;
	int				surfaceFlags;
	int				contents;
} materialFile_t;

static shaderInfo_t	shaderInfo[MAX_SHADER_INFO];
static int			numShaderInfo;
/* Dead-code reconstruction (not original source): the retail materials .bss holds 44 unreferenced zero bytes
   between numShaderInfo and subdivisions (0x00A1BBB4..0x00A1BBDF); no retail instruction uses them; see notes/LEAD_STORAGE_20261203.md */
int					materialUnused[11] = { 0 };

extern "C" float	subdivisions = 0;
extern "C" int	FS_ReadFile( const char *qpath, void **buffer );
extern "C" void	FS_FreeFile( void *buffer );
float	LittleFloatRead_Util( int l );

/*
===============
ShaderInfoForShaderNoCreate
===============
*/
shaderInfo_t *ShaderInfoForShaderNoCreate( const char *shader ) {
	int		i;

	for ( i = 0 ; i < numShaderInfo ; i++ ) {
		if ( !strcmp( shader, shaderInfo[i].shader ) ) {
			return &shaderInfo[i];
		}
	}
	return NULL;
}

// Dead-code reconstruction (not original source). This returns zero; no caller or matching declaration was found in the surviving tool evidence.
int MaterialFileDefaultFlags( void ) {
	return 0;
}

/*
===============
SwapMaterialFile
===============
*/
#line 68
void SwapMaterialFile( materialFile_t *info ) {
	assert( info );

	Swap_InitBigEndian();
	info->sortKey = LittleShort_Util( info->sortKey );
	info->textureCount = LittleShort_Util( info->textureCount );
	info->stateBitsCount = LittleLong_Util( info->stateBitsCount );
	info->toolFlags = LittleShort_Util( info->toolFlags );
	info->maxDeformMove = LittleFloatRead_Util( *(int *)&info->maxDeformMove );
	info->width = LittleShort_Util( info->width );
	info->height = LittleShort_Util( info->height );
	info->tessSize = LittleFloatRead_Util( FloatAsInt( &info->tessSize ) );
	info->surfaceFlags = LittleLong_Util( info->surfaceFlags );
	info->contents = LittleLong_Util( info->contents );
	Swap_Init();
}

/*
===============
ShaderInfoForShader
===============
*/
#line 152
shaderInfo_t *ShaderInfoForShader( const char *shader ) {
	shaderInfo_t	*si;
	char			filename[MAX_OS_PATH];
	materialFile_t	*info;
	int				fileLength;
	si = ShaderInfoForShaderNoCreate( shader );
	if ( si ) {
		return si;
	}

	si = &shaderInfo[numShaderInfo];
	numShaderInfo++;

	assert( targetPlatform );
	assert( targetPlatform->materialDirectory );
	assert( targetPlatform->materialDirectory[0] );
	sprintf( filename, "%s/%s", targetPlatform->materialDirectory, shader );
	fileLength = FS_ReadFile( filename, (void **)&info );
	if ( fileLength < 0 && !strcmp( shader, "$default" ) ) {
		Error( "Cannot find material '$default'" );
	}
	if ( fileLength < 0 ) {
		return ShaderInfoForShader( "$default" );
	}

	if ( !targetPlatform->littleEndian ) {
		SwapMaterialFile( info );
	}
	info->name += (int)info;
	info->refImage += (int)info;

	strcpy( si->shader, shader );
	si->surfaceFlags = info->surfaceFlags;
	si->contents = info->contents;
	si->toolFlags = info->toolFlags;
	si->hasLightmap = ( info->gameFlags >> 1 ) & 1;
	si->isOccluder = info->toolFlags & 1;
	si->subdivisions = info->tessSize;
	if ( si->subdivisions == 0 ) {
		si->subdivisions = subdivisions;
	}
	si->smoothingGroup = 0;
	si->centerTexCoords = ( info->toolFlags & 0x80 ) != 0;
	si->noDraw = ( si->surfaceFlags & SURF_NODRAW ) != 0;
	si->noLightmapMerge = ( info->contents & CONTENTS_NONCOLLIDING ) || ( info->toolFlags & 0x70 ) == 0x20;
	si->width = info->width;
	si->height = info->height;
	si->unused120 = 0;

	FS_FreeFile( info );

	return si;
}
