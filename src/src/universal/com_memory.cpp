#include <windows.h>
#include "../../common/q_shared.h"
#include "assertive.h"
#include "dvar.h"
#include "com_memory.h"
int marker_com_memory;
#define HUNK_MAGIC				0x89537892
#define HUNK_FREE_MAGIC			0x89537893
#define HUNK_MAX_ALIGNEMT		4096
#define FILE_HASH_SIZE			1024

struct fileData_s
{
	void *data;
	fileData_s *next;
	unsigned char type;
	char name[1];
};

typedef struct
{
	int permanent;
	int temp;
} hunkUsed_t;

struct hunkHeader_t
{
	unsigned int magic;
	int size;
	const char *name;
	int dummy;
};

struct XAnimParts_s;
struct XModel;
struct Material;
struct GfxImage;
struct snd_alias_list_t;
struct SndCurve;
struct clipMap_t;
struct GfxWorld;
struct GfxLightDef;
struct Font_s;
struct MenuList;
struct menuDef_t;
struct LocalizeEntry;
struct WeaponDef;
struct SndDriverGlobals;
struct EffectTemplate;
struct FxImpactTable;
struct RawFile;

typedef union
{
	struct XAnimParts_s *parts;
	struct XModel *model;
	struct Material *material;
	struct GfxImage *image;
	struct snd_alias_list_t *sound;
	struct SndCurve *sndCurve;
	struct clipMap_t *clipMap;
	struct GfxWorld *world;
	struct GfxLightDef *lightDef;
	struct Font_s *font;
	struct MenuList *menuList;
	struct menuDef_t *menu;
	struct LocalizeEntry *localize;
	struct WeaponDef *weapon;
	struct SndDriverGlobals *sndDriverGlobals;
	struct EffectTemplate *fx;
	struct FxImpactTable *impactFx;
	struct RawFile *rawfile;
	void *data;
} XAssetHeader;

#line 34
bool Sys_IsMainThread( void );
bool Sys_IsRenderThread( void );
long FS_HashFileName( const char *fname, int hashSize );
int FS_LoadStack( void );
void Com_Memset( void *dest, int val, int count );

static fileData_s *com_hunkData;
static fileData_s *com_fileDataHashTable[FILE_HASH_SIZE];
static int g_largeLocalPos = 0;
static unsigned char *s_hunkData = NULL;
static unsigned char *s_origHunkData = NULL;
static int s_hunkTotal;
static hunkUsed_t hunk_low;
static hunkUsed_t hunk_high;

void Z_FreeInternal( void *ptr )
{
	free( ptr );
}

void Z_VirtualFreeInternal( void *ptr )
{
	VirtualFree( ptr, 0, MEM_RELEASE );
}

void Z_VirtualDecommitInternal( void *ptr, int size )
{
	VirtualFree( ptr, size, MEM_DECOMMIT );
}

#line 220
static void Z_MallocFailed( int size )
{
	assertFail( va( "Z_Malloc: failed to allocate %d bytes", size ) );
	Com_Printf( "Z_Malloc: failed to allocate %d bytes\n", size );
	Com_Error( ERR_FATAL, "Z_Malloc: EXE_ERR_OUT_OF_MEMORY" );
}

static void *Z_TryMallocGarbageInternal( int size )
{
	return malloc( size );
}

void *Z_TryMallocInternal( int size )
{
	void *buf;

	buf = Z_TryMallocGarbageInternal( size );
	if ( buf )
		Com_Memset( buf, 0, size );
	return buf;
}

void *Z_MallocInternal( int size )
{
	void *buf;

	buf = Z_TryMallocInternal( size );
	if ( !buf )
		Z_MallocFailed( size );
	return buf;
}

void *Z_MallocGarbageInternal( int size )
{
	void *buf;

	buf = Z_TryMallocGarbageInternal( size );
	if ( !buf )
		Z_MallocFailed( size );
	return buf;
}

void *Z_TryVirtualAllocInternal( int size )
{
	return VirtualAlloc( NULL, size, MEM_COMMIT, PAGE_READWRITE );
}

#line 519
void *Z_VirtualAllocInternal( int size )
{
	void *buf;

	buf = Z_TryVirtualAllocInternal( size );
	if ( !buf )
	{
		assertFail( va( "Z_VirtualAlloc: failed to allocate %d bytes", size ) );
		Com_Printf( "Z_VirtualAlloc: failed to allocate %d bytes\n", size );
		Com_Error( ERR_FATAL, "Z_VirtualAlloc: EXE_ERR_OUT_OF_MEMORY" );
	}
	return buf;
}

void *Z_VirtualReserveInternal( int size )
{
	return VirtualAlloc( NULL, size, MEM_RESERVE, PAGE_READWRITE );
}

#line 547
void Z_VirtualCommitInternal( void *ptr, int size )
{
	if ( !VirtualAlloc( ptr, size, MEM_COMMIT, PAGE_READWRITE ) )
	{
		assertFail( va( "Z_VirtualCommit: failed to allocate %d bytes", size ) );
		Com_Printf( "Z_VirtualCommit: failed to allocate %d bytes\n", size );
		Com_Error( ERR_FATAL, "Z_VirtualCommit: EXE_ERR_OUT_OF_MEMORY" );
	}
}

char *CopyStringInternal( const char *in )
{
	char *out;

	out = (char *)Z_MallocInternal( I_strlen( in ) + 1 );
	strcpy( out, in );
	return out;
}

void ReplaceStringInternal( char **str, const char *in )
{
	unsigned int len;
	char *s;

	len = I_strlen( in );
	s = *str;
	if ( !s || I_strlen( s ) < len )
	{
		if ( s )
			Z_FreeInternal( s );
		s = (char *)Z_MallocInternal( len + 1 );
		*str = s;
	}
	strcpy( s, in );
}

#line 799
void Com_InitHunkMemory( void )
{
	assert( Sys_IsMainThread() );
	assert( !s_hunkData );

	if ( FS_LoadStack() )
		Com_Error( ERR_FATAL, "Hunk initialization failed. File system load stack not zero" );

	s_hunkTotal = Dvar_RegisterInt( "com_hunkMegs", 176, 128, 512, 0x1021 )->current.integer << 20;
	s_hunkData = (unsigned char *)Z_TryVirtualAllocInternal( s_hunkTotal );
	if ( !s_hunkData )
		Com_Error( ERR_FATAL, va( "EXE_ERR_HUNK_ALLOC_FAILED%i", s_hunkTotal / ( 1024 * 1024 ) ) );
	memset( s_hunkData, 0xCE, s_hunkTotal );
	s_origHunkData = s_hunkData;

	Hunk_Clear();
}

#line 877
void Com_FreeHunkMemory( void )
{
	assert( Sys_IsMainThread() );
	assert( s_hunkData );
	assert( s_origHunkData );

	Z_VirtualFreeInternal( s_origHunkData );
	s_hunkData = NULL;
	s_origHunkData = NULL;
	s_hunkTotal = 0;
	memset( &hunk_low, 0, sizeof( hunk_low ) );
	memset( &hunk_high, 0, sizeof( hunk_high ) );
}

static void *Hunk_FindDataForFileInternal( int type, const char *name, int hash )
{
	fileData_s *searchFileData;

	for ( searchFileData = com_fileDataHashTable[hash]; searchFileData; searchFileData = searchFileData->next )
	{
		if ( searchFileData->type == type && !stricmp( searchFileData->name, name ) )
			return searchFileData->data;
	}
	return NULL;
}

void *Hunk_FindDataForFile( int type, const char *name )
{
	int hash;

	hash = FS_HashFileName( name, FILE_HASH_SIZE );
	return Hunk_FindDataForFileInternal( type, name, hash );
}

#line 939
int Hunk_DataOnHunk( void *data )
{
	assert( Sys_IsMainThread() );
	assert( s_hunkData );

	if ( data < s_hunkData )
		return 0;
	return data < s_hunkData + s_hunkTotal;
}

#line 959
const char *Hunk_SetDataForFile( int type, const char *name, void *data, void *( *alloc )( int size ) )
{
	fileData_s *fileData;
	int hash;

	assert( Sys_IsMainThread() );

	hash = FS_HashFileName( name, FILE_HASH_SIZE );
	assert( !Hunk_FindDataForFileInternal( type, name, hash ) );

#line 974
	fileData = (fileData_s *)alloc( I_strlen( name ) + 10 );
	fileData->data = data;
	fileData->type = type;
	assert( type == fileData->type );
	strcpy( fileData->name, name );
	fileData->next = com_fileDataHashTable[hash];
	com_fileDataHashTable[hash] = fileData;
	return fileData->name;
}

#line 991
void Hunk_AddData( int type, void *data, void *( *alloc )( int size ) )
{
	fileData_s *fileData;

	assert( Sys_IsMainThread() );

#line 1002
	fileData = (fileData_s *)alloc( 9 );
	fileData->data = data;
	fileData->type = type;
	assert( type == fileData->type );
	fileData->next = com_hunkData;
	com_hunkData = fileData;
}

#line 1017
void Hunk_OverrideDataForFile( int type, const char *name, void *data )
{
	int hash;
	fileData_s *searchFileData;

	assert( Sys_IsMainThread() );

#line 1028
	hash = FS_HashFileName( name, FILE_HASH_SIZE );
	for ( searchFileData = com_fileDataHashTable[hash]; searchFileData; searchFileData = searchFileData->next )
	{
		if ( searchFileData->type == type && !stricmp( searchFileData->name, name ) )
		{
			searchFileData->data = data;
			return;
		}
	}
	assertFail( "Hunk_OverrideDataForFile: could not find data" );
}

#line 1048
static void Hunk_ClearDataFor( fileData_s **pFileData, unsigned char *low, unsigned char *high )
{
	fileData_s *fileData;

	assert( Sys_IsMainThread() );
	while ( *pFileData )
	{
		fileData = *pFileData;
		if ( (unsigned char *)fileData < low || (unsigned char *)fileData >= high )
			pFileData = &fileData->next;
		else
			*pFileData = fileData->next;
	}
}

#line 1097
void Hunk_ClearData( void )
{
	unsigned char *low;
	unsigned char *high;
	unsigned int hash;

	assert( Sys_IsMainThread() );
	low = s_hunkData + hunk_low.permanent;
	high = s_hunkData + s_hunkTotal - hunk_high.permanent;
	for ( hash = 0; hash < FILE_HASH_SIZE; hash++ )
		Hunk_ClearDataFor( &com_fileDataHashTable[hash], low, high );
	Hunk_ClearDataFor( &com_hunkData, low, high );
}

#line 1153
// Dead-code reconstruction (not original source): helper name inferred.
static void Hunk_EnumDataFor( fileData_s *fileData, int type, void ( *func )( XAssetHeader data, void *inData ), void *inData )
{
	XAssetHeader header;

	for ( ; fileData; fileData = fileData->next )
	{
		if ( fileData->type == type )
		{
			switch ( fileData->type )
			{
			case 4:
				header.data = fileData->data;
				func( header, inData );
				break;
			}
		}
	}
}

void Hunk_EnumData( int type, void ( *func )( XAssetHeader data, void *inData ), void *inData )
{
	unsigned int hash;

	switch ( type )
	{
	case 1:
		type = 4;
		break;
	default:
		return;
	}
	for ( hash = 0; hash < FILE_HASH_SIZE; hash++ )
		Hunk_EnumDataFor( com_fileDataHashTable[hash], type, func, inData );
}

#line 1209
int Hunk_SetMark( void )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryHighClear();
	return hunk_high.permanent;
}

#line 1224
void Hunk_ClearToMark( int mark )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryHighClear();
	hunk_high.temp = mark;
	hunk_high.permanent = mark;
	Hunk_ClearData();
}

#line 1244
int Hunk_SetMarkLow( void )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryClear();
	return hunk_low.permanent;
}

#line 1259
void Hunk_ClearToMarkLow( int mark )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryClear();
	hunk_low.temp = mark;
	hunk_low.permanent = mark;
	Hunk_ClearData();
}

#line 1280
void Hunk_Clear( void )
{
	assert( Sys_IsMainThread() );
	hunk_low.permanent = 0;
	hunk_low.temp = 0;
	hunk_high.permanent = 0;
	hunk_high.temp = 0;
	Hunk_ClearData();
}

#line 1306
int Hunk_Used( void )
{
	assert( Sys_IsMainThread() || Sys_IsRenderThread() );
	return hunk_low.permanent + hunk_high.permanent;
}

#line 1331
void *Hunk_AllocInternal( int size )
{
	assert( Sys_IsMainThread() );
	return Hunk_AllocAlignInternal( size, 32 );
}

#line 1362
void *Hunk_AllocAlignInternal( int size, int alignment )
{
	unsigned char *buf;

	assert( Sys_IsMainThread() );
	assert( s_hunkData );

#line 1374
	assert( !(alignment & (alignment - 1)) );
	assert( alignment <= HUNK_MAX_ALIGNEMT );

#line 1392
	alignment--;

	Hunk_CheckTempMemoryHighClear();
	hunk_high.permanent = ( hunk_high.permanent + size + alignment ) & ~alignment;
	hunk_high.temp = hunk_high.permanent;
	buf = s_hunkData + s_hunkTotal - hunk_high.permanent;
	if ( hunk_low.temp + hunk_high.temp > s_hunkTotal )
	{
		Com_Error( ERR_DROP, "Hunk_AllocAlign failed on %i bytes (total %i MB, low %i MB, high %i MB)", size,
			s_hunkTotal / ( 1024 * 1024 ), hunk_low.temp / ( 1024 * 1024 ), hunk_high.temp / ( 1024 * 1024 ) );
	}
	assert( !(((int)buf) & alignment) );
	memset( buf, 0, size );
	return buf;
}

#line 1421
void *Hunk_AllocateTempMemoryHighInternal( int size )
{
	unsigned char *buf;

	assert( Sys_IsMainThread() );
	assert( s_hunkData );

#line 1438
	hunk_high.temp = ( hunk_high.temp + size + 15 ) & ~15;
	if ( hunk_low.temp + hunk_high.temp > s_hunkTotal )
	{
		Com_Error( ERR_DROP, "Hunk_AllocateTempMemoryHigh: failed on %i bytes (total %i MB, low %i MB, high %i MB)", size,
			s_hunkTotal / ( 1024 * 1024 ), hunk_low.temp / ( 1024 * 1024 ), hunk_high.temp / ( 1024 * 1024 ) );
	}
	buf = s_hunkData + s_hunkTotal - hunk_high.temp;
	assert( !(((int)buf) & 15) );
	return buf;
}

#line 1461
void Hunk_ClearTempMemoryHigh( void )
{
	assert( Sys_IsMainThread() );
	hunk_high.temp = hunk_high.permanent;
}

#line 1490
void *Hunk_AllocLowInternal( int size )
{
	assert( Sys_IsMainThread() );
	return Hunk_AllocLowAlignInternal( size, 32 );
}

#line 1521
void *Hunk_AllocLowAlignInternal( int size, int alignment )
{
	unsigned char *buf;

	assert( Sys_IsMainThread() );
	assert( s_hunkData );

#line 1533
	assert( !(alignment & (alignment - 1)) );
	assert( alignment <= HUNK_MAX_ALIGNEMT );

#line 1550
	alignment--;

	Hunk_CheckTempMemoryClear();
	hunk_low.permanent = ( hunk_low.permanent + alignment ) & ~alignment;
	buf = s_hunkData + hunk_low.permanent;
	hunk_low.permanent += size;
	hunk_low.temp = hunk_low.permanent;
	if ( hunk_low.temp + hunk_high.temp > s_hunkTotal )
	{
		Com_Error( ERR_DROP, "Hunk_AllocLowAlign failed on %i bytes (total %i MB, low %i MB, high %i MB)", size,
			s_hunkTotal / ( 1024 * 1024 ), hunk_low.temp / ( 1024 * 1024 ), hunk_high.temp / ( 1024 * 1024 ) );
	}
	assert( !(((int)buf) & alignment) );
	memset( buf, 0, size );
	return buf;
}

#line 1576
void Hunk_ConvertTempToPermLowInternal( void )
{
	assert( Sys_IsMainThread() );
	assert( s_hunkData );

	assert( hunk_low.temp >= hunk_low.permanent );
	hunk_low.permanent = hunk_low.temp;
}

#line 1602
void *Hunk_AllocateTempMemoryInternal( int size )
{
	void *buf;
	hunkHeader_t *hdr;
	int prevTemp;

	assert( Sys_IsMainThread() );

#line 1622
	if ( !s_hunkData )
		return Z_MallocInternal( size );

	size += sizeof( hunkHeader_t );
	prevTemp = hunk_low.temp;
	hunk_low.temp = ( hunk_low.temp + 15 ) & ~15;
	buf = s_hunkData + hunk_low.temp;
	hunk_low.temp += size;
	if ( hunk_low.temp + hunk_high.temp > s_hunkTotal )
	{
		Com_Error( ERR_DROP, "Hunk_AllocateTempMemory: failed on %i bytes (total %i MB, low %i MB, high %i MB), needs %i more hunk bytes", size,
			s_hunkTotal / ( 1024 * 1024 ), hunk_low.temp / ( 1024 * 1024 ), hunk_high.temp / ( 1024 * 1024 ),
			hunk_low.temp + hunk_high.temp - s_hunkTotal );
	}

	hdr = (hunkHeader_t *)buf;
	buf = (void *)( hdr + 1 );
	assert( !(((int)buf) & 15) );
	hdr->magic = HUNK_MAGIC;
	hdr->size = hunk_low.temp - prevTemp;
	return buf;
}

#line 1662
void *Hunk_ReallocateTempMemoryInternal( int size )
{
	void *buf;

	assert( Sys_IsMainThread() );
	assert( s_hunkData );

	hunk_low.temp = ( hunk_low.permanent + 31 ) & ~31;
	buf = s_hunkData + hunk_low.temp;
	hunk_low.temp += size;
	if ( hunk_low.temp + hunk_high.temp > s_hunkTotal )
	{
		Com_Error( ERR_DROP, "Hunk_ReallocateTempMemory: failed on %i bytes (total %i MB, low %i MB, high %i MB)", size,
			s_hunkTotal / ( 1024 * 1024 ), hunk_low.temp / ( 1024 * 1024 ), hunk_high.temp / ( 1024 * 1024 ) );
	}
	return buf;
}

#line 1695
void Hunk_FreeTempMemory( void *buf )
{
	hunkHeader_t *hdr;

	assert( Sys_IsMainThread() );

#line 1707
	if ( !s_hunkData )
	{
		Z_FreeInternal( buf );
		return;
	}

	hdr = ( (hunkHeader_t *)buf ) - 1;
	if ( hdr->magic != HUNK_MAGIC )
		Com_Error( ERR_FATAL, "Hunk_FreeTempMemory: bad magic" );
	hdr->magic = HUNK_FREE_MAGIC;
	assert( hdr == (void *)( s_hunkData + ((hunk_low.temp - hdr->size + 15) & ~15) ) );
	hunk_low.temp -= hdr->size;
}

#line 1733
void Hunk_ClearTempMemory( void )
{
	assert( Sys_IsMainThread() );
	if ( s_hunkData )
		hunk_low.temp = hunk_low.permanent;
}

#line 1753
void Hunk_CheckTempMemoryClear( void )
{
	assert( Sys_IsMainThread() );
	assert( s_hunkData );
	assert( hunk_low.temp == hunk_low.permanent );
}

#line 1766
void Hunk_CheckTempMemoryHighClear( void )
{
	assert( Sys_IsMainThread() );
	assert( s_hunkData );
	assert( hunk_high.temp == hunk_high.permanent );
}

#line 1781
int Hunk_HideTempMemory( void )
{
	int permanent;

	assert( Sys_IsMainThread() );
	permanent = hunk_low.permanent;
	hunk_low.permanent = hunk_low.temp;
	return permanent;
}

#line 1799
void Hunk_ShowTempMemory( int permanent )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryClear();
	hunk_low.permanent = permanent;
}

#line 1814
int Hunk_HideTempMemoryHigh( void )
{
	int permanent;

	assert( Sys_IsMainThread() );
	permanent = hunk_high.permanent;
	hunk_high.permanent = hunk_high.temp;
	return permanent;
}

#line 1832
void Hunk_ShowTempMemoryHigh( int permanent )
{
	assert( Sys_IsMainThread() );
	Hunk_CheckTempMemoryHighClear();
	hunk_high.permanent = permanent;
}
