#include "cmdlib.h"
#include "mathlib.h"
#include "bspfile.h"
#include "q_shared.h"
#include "../src/universal/q_parse.h"
#include "../src/universal/assertive.h"
#include <windows.h>

#define LittleShort( x )	LittleShort_Util( x )
#define LittleLong( x )		LittleLong_Util( x )

#define BSP_EXTENSION_SUFFIX		"bsp"
#define PORTAL_EXTENSION_SUFFIX		"prt"
#define POLYFILE_EXTENSION_SUFFIX	"poly"

//=============================================================================

int			nummodels;
dmodel_t	dmodels[MAX_MAP_MODELS];

int			numShaders;
dmaterial_t	dshaders[MAX_MAP_MATERIALS];

char		dEntstring[MAX_MAP_ENTSTRING];

int			numleafs;
dleaf_t		dleafs[MAX_MAP_LEAFS];

int			numplanes;
dplane_t	dplanes[MAX_MAP_PLANES];

int			numnodes;
dnode_t		dnodes[MAX_MAP_NODES];

int			numleafsurfaces;
int			dleafsurfaces[MAX_MAP_LEAFFACES];

int			numleafbrushes;
int			dleafbrushes[MAX_MAP_LEAFBRUSHES];

int			numbrushes;
dbrush_t	dbrushes[MAX_MAP_BRUSHES];

int			numbrushsides;
dbrushside_t	dbrushsides[MAX_MAP_BRUSHSIDES];

int			collisionVertCount;
dcollisionVert_t	collisionVerts[MAX_MAP_COLLISIONVERTS];

int			collisionEdgeCount;
dcollisionEdge_t	collisionEdges[MAX_MAP_COLLISIONEDGES];

int			collisionTriCount;
dcollisionTri_t	collisionTris[MAX_MAP_COLLISIONTRIS];

int			collisionBorderCount;
dcollisionBorder_t	collisionBorders[MAX_MAP_COLLISIONBORDERS];

int			collisionPartCount;
dcollisionPartition_t	collisionParts[MAX_MAP_COLLISIONPARTITIONS];

int			collisionAabbCount;
CollisionAabbTree	collisionAabbs[MAX_MAP_COLLISIONAABBS];

int			numLightBytes;
byte		lightBytes[MAX_MAP_LIGHTBYTES];

int			lightGridPointCount;
dlightGridEntry_t	lightGridPoints[MAX_MAP_LIGHTGRID_ENTRIES];

int			lightGridColorCount;
dlightGridColors_t	lightGridColors[MAX_MAP_LIGHTGRID_COLORS];

int			numLights;
dlight_t	dlights[MAX_MAP_LIGHTS];

drawVert_t	drawVerts[MAX_MAP_DRAW_VERTS];

int			numVisBytes;
byte		visBytes[MAX_MAP_VISIBILITY];

int			numDrawVerts;
dvertex_t	bspVertices[MAX_MAP_DRAW_VERTS];

int			diskVertCount;
DiskGfxVertex	diskGfxVertices[MAX_MAP_DRAW_VERTS];

int			numDrawIndexes;
unsigned short	drawIndexes[MAX_MAP_DRAW_INDICES];

int			numTriangleSurfaces;
dtriangleSoup_t	diskTriSoups[MAX_MAP_TRIANGLE_SURFS];	// Same-role CoD5 cod2rad64.map bspfile.obj global; CoD2 Mac STABS DiskTriangleSoup type corroborates lineage.

int			numCullGroups;
DiskGfxCullGroup	cullGroups[MAX_MAP_CULLGROUPS];

int			numCullGroupIndexes;
int			cullGroupIndexes[MAX_MAP_CULLGROUP_INDEXES];

int			shadowVertCount;
vec3_t		shadowVerts[MAX_MAP_SHADOW_VERTS];

int			shadowIndexCount;
unsigned short	shadowIndices[MAX_MAP_SHADOW_INDICES];

int			shadowClusterCount;
dshadowCluster_t	shadowClusters[MAX_MAP_SHADOW_CLUSTERS];

int			shadowAabbCount;
dshadowAabbTree_t	shadowAabbTrees[MAX_MAP_SHADOW_AABBS];

int			shadowSourceCount;
dshadowSource_t	shadowSources[MAX_MAP_SHADOW_SOURCES];

int			numPortalVerts;
vec3_t		dportalVerts[MAX_MAP_PORTAL_VERTS];

int			numOccluders;
DiskGfxOccluder	doccluders[MAX_MAP_OCCLUDERS];

int			numOccluderPlanes;
int			occluderPlanes[MAX_MAP_OCCLUDER_PLANES];

int			numOccluderEdges;
cod_bsp_occluder_edge_t	doccluderEdges[MAX_MAP_OCCLUDER_EDGES];

int			numOccluderIndexes;
unsigned short	occluderIndexes[MAX_MAP_OCCLUDER_INDEXES];

int			numAABBTrees;
DiskGfxAabbTree	daabbtrees[MAX_MAP_AABB_TREES];

int			numCells;
DiskGfxCell	dcells[MAX_MAP_CELLS];

int			numPortals;
DiskGfxPortal	dportals[MAX_MAP_BSP_PORTALS];

int			numPathBytes = 0;
byte		dpaths[MAX_MAP_PATHBYTES];

int			num_entities;
entity_t	entities[MAX_MAP_ENTITIES];

char		bspFileExtension[10];
char		prtFileExtension[10];
char		polyFileExtension[10];

//=============================================================================

/*
=============
LongSwap
=============
*/
static int LongSwap( int l ) {
	byte	b1, b2, b3, b4;

	b1 = l & 255;
	b2 = ( l >> 8 ) & 255;
	b3 = ( l >> 16 ) & 255;
	b4 = ( l >> 24 ) & 255;

	return ( (int)b1 << 24 ) + ( (int)b2 << 16 ) + ( (int)b3 << 8 ) + b4;
}

/*
=============
SwapInt
=============
*/
static void SwapInt( int *value ) {
	*value = LittleLong( *value );
}

/*
=============
SwapVec3
=============
*/
static void SwapVec3( int *v ) {
	SwapInt( &v[0] );
	SwapInt( &v[1] );
	SwapInt( &v[2] );
}

/*
=============
SwapBlock

If all values are 32 bits, this can be used to swap everything
=============
*/
static void SwapBlock( int *block, int sizeOfBlock ) {
	int		i;

	sizeOfBlock >>= 2;
	for ( i = 0 ; i < sizeOfBlock ; i++ ) {
		block[i] = LittleLong( block[i] );
	}
}

/*
=============
SwapShortBlock
=============
*/
#line 281
static void SwapShortBlock( unsigned short *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i] = LittleShort( data[i] );
	}
}

/*
=============
SwapShadowAabbTrees
=============
*/
#line 295
static void SwapShadowAabbTrees( dshadowAabbTree_t *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len % sizeof( data[0] ) == 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].firstChildIndex = LittleLong( data[i].firstChildIndex );
		data[i].childCount = LittleShort( data[i].childCount );
		if ( data[i].isLeaf ) {
			data[i].u.triSoupIndex = LittleLong( data[i].u.triSoupIndex );
		} else {
			data[i].u.shared.shadowIndex = LittleLong( data[i].u.shared.shadowIndex );
			data[i].u.shared.shadowIndexCount = LittleLong( data[i].u.shared.shadowIndexCount );
		}
		SwapVec3( (int *)data[i].mins );
		SwapVec3( (int *)data[i].maxs );
	}
}

/*
=============
SwapMaterials
=============
*/
#line 327
static void SwapMaterials( dmaterial_t *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len % sizeof( dmaterial_t ) == 0 );

	count = len / sizeof( dmaterial_t );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].surfaceFlags = LittleLong( data[i].surfaceFlags );
		data[i].contentFlags = LittleLong( data[i].contentFlags );
	}
}

/*
=============
SwapTriangleSoups
=============
*/
#line 368
static void SwapTriangleSoups( void *dataIn, int len ) {
	dtriangleSoup_t	*data;
	int		count;
	int		i;

	assert( dataIn );
	assert( len >= 0 );

	data = (dtriangleSoup_t *)dataIn;
	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].materialIndex = LittleShort( data[i].materialIndex );
		data[i].lightmapIndex = LittleShort( data[i].lightmapIndex );
		data[i].firstVertex = LittleLong( data[i].firstVertex );
		data[i].vertexCount = LittleShort( data[i].vertexCount );
		data[i].indexCount = LittleShort( data[i].indexCount );
		data[i].firstIndex = LittleLong( data[i].firstIndex );
	}
}

/*
=============
SwapOccluders
=============
*/
#line 394
static void SwapOccluders( DiskGfxOccluder *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].firstPlane = LittleLong( data[i].firstPlane );
		data[i].planeCount = LittleShort( data[i].planeCount );
		data[i].edgeCount = LittleShort( data[i].edgeCount );
		data[i].firstEdge = LittleLong( data[i].firstEdge );
		data[i].firstPortalVertex = LittleLong( data[i].firstPortalVertex );
		data[i].portalVertexCount = LittleShort( data[i].portalVertexCount );
	}
}

/*
=============
SwapCollisionPartitions
=============
*/
#line 419
static void SwapCollisionPartitions( dcollisionPartition_t *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].checkStamp = LittleShort( data[i].checkStamp );
		data[i].firstTri = LittleLong( data[i].firstTri );
		data[i].firstBorder = LittleLong( data[i].firstBorder );
	}
}

/*
=============
SwapCollisionAabbs
=============
*/
#line 441
static void SwapCollisionAabbs( CollisionAabbTree *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		SwapVec3( (int *)data[i].origin );
		SwapVec3( (int *)data[i].halfSize );
		data[i].materialIndex = LittleShort( data[i].materialIndex );
		data[i].childCount = LittleShort( data[i].childCount );
		data[i].u.firstChildIndex = LittleLong( data[i].u.firstChildIndex );
	}
}

/* Dead-code reconstruction (not original source): legacy disk-light
   endian conversion. Existing dlight_t and numLights/dlights declarations
   retain this format. Original CoDMP R_LoadLights consumes 72-byte records
   with the corresponding 32-bit fields. The discarded helper identity
   and membership here are inferred. */
/*
=============
SwapLights
=============
*/
static void SwapLights( dlight_t *data, int len ) {
	int count;
	int i;
	int j;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].type = LittleLong( data[i].type );
		SwapVec3( (int *)data[i].color );
		SwapVec3( (int *)data[i].origin );
		SwapVec3( (int *)data[i].dir );
		for ( j = 0 ; j < sizeof( data[i].reserved ) / sizeof( data[i].reserved[0] ) ; j++ ) {
			data[i].reserved[j] = LittleLong( data[i].reserved[j] );
		}
	}
}

/*
=============
SwapLightGridEntries
=============
*/
#line 513
static void SwapLightGridEntries( dlightGridEntry_t *data, int len ) {
	int		count;
	int		i;

	assert( data );
	assert( len >= 0 );

	count = len / sizeof( data[0] );
	for ( i = 0 ; i < count ; i++ ) {
		data[i].xyz = LittleLong( data[i].xyz );
		data[i].colorsIndex = LittleShort( data[i].colorsIndex );
	}
}

/*
=============
SwapPathShort

Swaps a short and returns its value in native byte order
=============
*/
static short SwapPathShort( short *value, qboolean toNative ) {
	short	native;

	if ( !toNative ) {
		native = *value;
		*value = LittleShort( *value );
	} else {
		*value = LittleShort( *value );
		native = *value;
	}
	return native;
}

/*
=============
SwapPathData
=============
*/
#line 555
static void SwapPathData( byte *data, int len, qboolean toNative ) {
	int		nodeCount;
	int		linkCount;
	int		i, j;

	assert( data );
	assert( len >= 0 );

	SwapInt( (int *)data );
	data += 4;
	nodeCount = SwapPathShort( (short *)data, toNative );
	data += 2;
	for ( i = 0 ; i < nodeCount ; i++ ) {
		linkCount = SwapPathShort( (short *)data, toNative );
		data += 2;
		for ( j = 0 ; j < linkCount ; j++ ) {
			*(short *)data = LittleShort( *(short *)data );
			data += 2;
			SwapInt( (int *)data );
			data += 4;
		}
	}
}

/*
=============
SwapLumpData
=============
*/
#line 594
void SwapLumpData( int lump, void *data, int maxCount, int count, int elemSize, qboolean toNative ) {
	int		len;

	assert( count >= 0 );
	assert( elemSize > 0 );

	if ( !count ) {
		return;
	}
	if ( count > maxCount ) {
		Error( "%i > %i\n", count, maxCount );
	}

	len = elemSize * count;
	assert( data );
	assert( len >= 0 );

	if ( !len ) {
		return;
	}

	switch ( lump ) {
	case LUMP_LIGHTBYTES:
	case LUMP_LIGHTGRID_COLORS:
	case LUMP_OCCLUDEREDGES:
	case LUMP_ENTITIES:
		break;
	case LUMP_LIGHTGRID_ENTRIES:
		SwapLightGridEntries( (dlightGridEntry_t *)data, len );
		break;
	case LUMP_VISIBILITY:
		((int *)data)[0] = LittleLong( ((int *)data)[0] );
		((int *)data)[1] = LittleLong( ((int *)data)[1] );
		break;
	case LUMP_PLANES:
	case LUMP_BRUSHSIDES:
	case LUMP_DRAWVERTS:
	case LUMP_CULLGROUPS:
	case LUMP_CULLGROUPINDEXES:
	case LUMP_SHADOWVERTS:
	case LUMP_SHADOWCLUSTERS:
	case LUMP_SHADOWSOURCES:
	case LUMP_PORTALVERTS:
	case LUMP_OCCLUDERPLANES:
	case LUMP_AABBTREES:
	case LUMP_CELLS:
	case LUMP_PORTALS:
	case LUMP_NODES:
	case LUMP_LEAFS:
	case LUMP_LEAFBRUSHES:
	case LUMP_LEAFSURFACES:
	case LUMP_COLLISIONVERTS:
	case LUMP_COLLISIONEDGES:
	case LUMP_COLLISIONTRIS:
	case LUMP_COLLISIONBORDERS:
	case LUMP_MODELS:
		if ( len & 3 ) {
			Error( "SwapLumpData: Not a multiple of 4 bytes" );
		} else {
			SwapBlock( (int *)data, len );
		}
		break;
	case LUMP_BRUSHES:
	case LUMP_DRAWINDICES:
	case LUMP_SHADOWINDICES:
	case LUMP_OCCLUDERINDEXES:
		if ( len & 1 ) {
			Error( "SwapLumpData: Not a multiple of 2 bytes" );
		} else {
			SwapShortBlock( (unsigned short *)data, len );
		}
		break;
	case LUMP_SHADOWAABBTREES:
		SwapShadowAabbTrees( (dshadowAabbTree_t *)data, len );
		break;
	case LUMP_MATERIALS:
		SwapMaterials( (dmaterial_t *)data, len );
		break;
	case LUMP_TRIANGLESOUPS:
		SwapTriangleSoups( data, len );
		break;
	case LUMP_OCCLUDERS:
		SwapOccluders( (DiskGfxOccluder *)data, len );
		break;
	case LUMP_PATHS:
		SwapPathData( (byte *)data, len, toNative );
		break;
	case LUMP_COLLISIONPARTITIONS:
		SwapCollisionPartitions( (dcollisionPartition_t *)data, len );
		break;
	case LUMP_COLLISIONAABBS:
		SwapCollisionAabbs( (CollisionAabbTree *)data, len );
		break;
	default:
		Error( "SwapLumpData: Unknown lump type" );
		break;
	}
}

/*
=============
SwapBSPFile

Byte swaps all data in a bsp file.
=============
*/
void SwapBSPFile( qboolean toNative ) {
	Swap_InitBigEndian();

	SwapLumpData( LUMP_MATERIALS, dshaders, MAX_MAP_MATERIALS, numShaders, sizeof( dshaders[0] ), toNative );
	SwapLumpData( LUMP_LIGHTBYTES, lightBytes, MAX_MAP_LIGHTBYTES, numLightBytes, sizeof( lightBytes[0] ), toNative );
	SwapLumpData( LUMP_LIGHTGRID_ENTRIES, lightGridPoints, MAX_MAP_LIGHTGRID_ENTRIES, lightGridPointCount, sizeof( lightGridPoints[0] ), toNative );
	SwapLumpData( LUMP_LIGHTGRID_COLORS, lightGridColors, MAX_MAP_LIGHTGRID_COLORS, lightGridColorCount, sizeof( lightGridColors[0] ), toNative );
	SwapLumpData( LUMP_PLANES, dplanes, MAX_MAP_PLANES, numplanes, sizeof( dplanes[0] ), toNative );
	SwapLumpData( LUMP_BRUSHSIDES, dbrushsides, MAX_MAP_BRUSHSIDES, numbrushsides, sizeof( dbrushsides[0] ), toNative );
	SwapLumpData( LUMP_BRUSHES, dbrushes, MAX_MAP_BRUSHES, numbrushes, sizeof( dbrushes[0] ), toNative );
	SwapLumpData( LUMP_TRIANGLESOUPS, diskTriSoups, MAX_MAP_TRIANGLE_SURFS, numTriangleSurfaces, sizeof( diskTriSoups[0] ), toNative );
	SwapLumpData( LUMP_DRAWVERTS, diskGfxVertices, MAX_MAP_DRAW_VERTS, diskVertCount, sizeof( diskGfxVertices[0] ), toNative );
	SwapLumpData( LUMP_DRAWINDICES, drawIndexes, MAX_MAP_DRAW_INDICES, numDrawIndexes, sizeof( drawIndexes[0] ), toNative );
	SwapLumpData( LUMP_CULLGROUPS, cullGroups, MAX_MAP_CULLGROUPS, numCullGroups, sizeof( cullGroups[0] ), toNative );
	SwapLumpData( LUMP_CULLGROUPINDEXES, cullGroupIndexes, MAX_MAP_CULLGROUP_INDEXES, numCullGroupIndexes, sizeof( cullGroupIndexes[0] ), toNative );
	SwapLumpData( LUMP_SHADOWVERTS, shadowVerts, MAX_MAP_SHADOW_VERTS, shadowVertCount, sizeof( shadowVerts[0] ), toNative );
	SwapLumpData( LUMP_SHADOWINDICES, shadowIndices, MAX_MAP_SHADOW_INDICES, shadowIndexCount, sizeof( shadowIndices[0] ), toNative );
	SwapLumpData( LUMP_SHADOWCLUSTERS, shadowClusters, MAX_MAP_SHADOW_CLUSTERS, shadowClusterCount, sizeof( shadowClusters[0] ), toNative );
	SwapLumpData( LUMP_SHADOWAABBTREES, shadowAabbTrees, MAX_MAP_SHADOW_AABBS, shadowAabbCount, sizeof( shadowAabbTrees[0] ), toNative );
	SwapLumpData( LUMP_SHADOWSOURCES, shadowSources, MAX_MAP_SHADOW_SOURCES, shadowSourceCount, sizeof( shadowSources[0] ), toNative );
	SwapLumpData( LUMP_PORTALVERTS, dportalVerts, MAX_MAP_PORTAL_VERTS, numPortalVerts, sizeof( dportalVerts[0] ), toNative );
	SwapLumpData( LUMP_OCCLUDERS, doccluders, MAX_MAP_OCCLUDERS, numOccluders, sizeof( doccluders[0] ), toNative );
	SwapLumpData( LUMP_OCCLUDERPLANES, occluderPlanes, MAX_MAP_OCCLUDER_PLANES, numOccluderPlanes, sizeof( occluderPlanes[0] ), toNative );
	SwapLumpData( LUMP_OCCLUDEREDGES, doccluderEdges, MAX_MAP_OCCLUDER_EDGES, numOccluderEdges, sizeof( doccluderEdges[0] ), toNative );
	SwapLumpData( LUMP_OCCLUDERINDEXES, occluderIndexes, MAX_MAP_OCCLUDER_INDEXES, numOccluderIndexes, sizeof( occluderIndexes[0] ), toNative );
	SwapLumpData( LUMP_AABBTREES, daabbtrees, MAX_MAP_AABB_TREES, numAABBTrees, sizeof( daabbtrees[0] ), toNative );
	SwapLumpData( LUMP_CELLS, dcells, MAX_MAP_CELLS, numCells, sizeof( dcells[0] ), toNative );
	SwapLumpData( LUMP_PORTALS, dportals, MAX_MAP_BSP_PORTALS, numPortals, sizeof( dportals[0] ), toNative );
	SwapLumpData( LUMP_NODES, dnodes, MAX_MAP_NODES, numnodes, sizeof( dnodes[0] ), toNative );
	SwapLumpData( LUMP_LEAFS, dleafs, MAX_MAP_LEAFS, numleafs, sizeof( dleafs[0] ), toNative );
	SwapLumpData( LUMP_LEAFBRUSHES, dleafbrushes, MAX_MAP_LEAFBRUSHES, numleafbrushes, sizeof( dleafbrushes[0] ), toNative );
	SwapLumpData( LUMP_LEAFSURFACES, dleafsurfaces, MAX_MAP_LEAFFACES, numleafsurfaces, sizeof( dleafsurfaces[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONVERTS, collisionVerts, MAX_MAP_COLLISIONVERTS, collisionVertCount, sizeof( collisionVerts[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONEDGES, collisionEdges, MAX_MAP_COLLISIONEDGES, collisionEdgeCount, sizeof( collisionEdges[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONTRIS, collisionTris, MAX_MAP_COLLISIONTRIS, collisionTriCount, sizeof( collisionTris[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONBORDERS, collisionBorders, MAX_MAP_COLLISIONBORDERS, collisionBorderCount, sizeof( collisionBorders[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONPARTITIONS, collisionParts, MAX_MAP_COLLISIONPARTITIONS, collisionPartCount, sizeof( collisionParts[0] ), toNative );
	SwapLumpData( LUMP_COLLISIONAABBS, collisionAabbs, MAX_MAP_COLLISIONAABBS, collisionAabbCount, sizeof( collisionAabbs[0] ), toNative );
	SwapLumpData( LUMP_MODELS, dmodels, MAX_MAP_MODELS, nummodels, sizeof( dmodels[0] ), toNative );
	SwapLumpData( LUMP_VISIBILITY, visBytes, MAX_MAP_VISIBILITY, numVisBytes, sizeof( visBytes[0] ), toNative );
	SwapLumpData( LUMP_ENTITIES, dEntstring, MAX_MAP_ENTSTRING, entdatasize, sizeof( dEntstring[0] ), toNative );
	if ( numPathBytes > 0 ) {
		SwapLumpData( LUMP_PATHS, dpaths, numPathBytes, numPathBytes, sizeof( dpaths[0] ), toNative );
	}

	Swap_Init();
}

/*
=============
GetLumpElements
=============
*/
int GetLumpElements( dheader_t *header, int lump, int size ) {
	int		length;

	length = header->lumps[lump].filelen;
	if ( header->lumps[lump].fileofs ) {
		if ( length % size ) {
			Error( "LoadBspFile: odd lump size" );
		}
		return length / size;
	}
	return 0;
}

/*
=============
SwapLumpInPlace
=============
*/
void SwapLumpInPlace( dheader_t *header, int lump, int size, qboolean toNative ) {
	byte	*data;
	int		count;

	data = (byte *)header + header->lumps[0].fileofs;
	count = GetLumpElements( header, lump, size );
	SwapLumpData( lump, data, count, count, size, toNative );
}

/*
=============
SwapBSPHeaderLumps
=============
*/
#line 805
void SwapBSPHeaderLumps( dheader_t *header, qboolean toNative ) {
	assert( header );

	if ( header->ident == BSP_IDENT ) {
		return;
	}
	if ( header->ident != LongSwap( BSP_IDENT ) ) {
		return;
	}

	Swap_InitBigEndian();
	SwapBlock( (int *)header, sizeof( dheader_t ) );
	Swap_Init();

	Swap_InitBigEndian();
	SwapLumpInPlace( header, LUMP_MATERIALS, sizeof( dmaterial_t ), toNative );
	SwapLumpInPlace( header, LUMP_LIGHTBYTES, sizeof( byte ), toNative );
	SwapLumpInPlace( header, LUMP_LIGHTGRID_ENTRIES, sizeof( dlightGridEntry_t ), toNative );
	SwapLumpInPlace( header, LUMP_LIGHTGRID_COLORS, sizeof( dlightGridColors_t ), toNative );
	SwapLumpInPlace( header, LUMP_PLANES, sizeof( dplane_t ), toNative );
	SwapLumpInPlace( header, LUMP_BRUSHSIDES, sizeof( dbrushside_t ), toNative );
	SwapLumpInPlace( header, LUMP_BRUSHES, sizeof( dbrush_t ), toNative );
	SwapLumpInPlace( header, LUMP_TRIANGLESOUPS, sizeof( dtriangleSoup_t ), toNative );
	SwapLumpInPlace( header, LUMP_DRAWVERTS, sizeof( DiskGfxVertex ), toNative );
	SwapLumpInPlace( header, LUMP_DRAWINDICES, sizeof( unsigned short ), toNative );
	SwapLumpInPlace( header, LUMP_CULLGROUPS, sizeof( DiskGfxCullGroup ), toNative );
	SwapLumpInPlace( header, LUMP_CULLGROUPINDEXES, sizeof( int ), toNative );
	SwapLumpInPlace( header, LUMP_SHADOWVERTS, sizeof( vec3_t ), toNative );
	SwapLumpInPlace( header, LUMP_SHADOWINDICES, sizeof( unsigned short ), toNative );
	SwapLumpInPlace( header, LUMP_SHADOWCLUSTERS, sizeof( dshadowCluster_t ), toNative );
	SwapLumpInPlace( header, LUMP_SHADOWAABBTREES, sizeof( dshadowAabbTree_t ), toNative );
	SwapLumpInPlace( header, LUMP_SHADOWSOURCES, sizeof( dshadowSource_t ), toNative );
	SwapLumpInPlace( header, LUMP_PORTALVERTS, sizeof( vec3_t ), toNative );
	SwapLumpInPlace( header, LUMP_OCCLUDERS, sizeof( DiskGfxOccluder ), toNative );
	SwapLumpInPlace( header, LUMP_OCCLUDERPLANES, sizeof( int ), toNative );
	SwapLumpInPlace( header, LUMP_OCCLUDEREDGES, sizeof( cod_bsp_occluder_edge_t ), toNative );
	SwapLumpInPlace( header, LUMP_OCCLUDERINDEXES, sizeof( unsigned short ), toNative );
	SwapLumpInPlace( header, LUMP_AABBTREES, sizeof( DiskGfxAabbTree ), toNative );
	SwapLumpInPlace( header, LUMP_CELLS, sizeof( DiskGfxCell ), toNative );
	SwapLumpInPlace( header, LUMP_PORTALS, sizeof( DiskGfxPortal ), toNative );
	SwapLumpInPlace( header, LUMP_NODES, sizeof( dnode_t ), toNative );
	SwapLumpInPlace( header, LUMP_LEAFS, sizeof( dleaf_t ), toNative );
	SwapLumpInPlace( header, LUMP_LEAFBRUSHES, sizeof( int ), toNative );
	SwapLumpInPlace( header, LUMP_LEAFSURFACES, sizeof( int ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONVERTS, sizeof( dcollisionVert_t ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONEDGES, sizeof( dcollisionEdge_t ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONTRIS, sizeof( dcollisionTri_t ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONBORDERS, sizeof( dcollisionBorder_t ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONPARTITIONS, sizeof( dcollisionPartition_t ), toNative );
	SwapLumpInPlace( header, LUMP_COLLISIONAABBS, sizeof( CollisionAabbTree ), toNative );
	SwapLumpInPlace( header, LUMP_MODELS, sizeof( dmodel_t ), toNative );
	SwapLumpInPlace( header, LUMP_VISIBILITY, sizeof( byte ), toNative );
	SwapLumpInPlace( header, LUMP_ENTITIES, sizeof( char ), toNative );
	if ( numPathBytes > 0 ) {
		SwapLumpInPlace( header, LUMP_PATHS, sizeof( byte ), toNative );
	}
	Swap_Init();
}

/*
=============
CopyLump
=============
*/
int CopyLump( dheader_t *header, int lump, void *dest, int size, int maxSize ) {
	int		length, ofs;

	length = header->lumps[lump].filelen;
	ofs = header->lumps[lump].fileofs;

	if ( length % size ) {
		Error( "LoadBspFile: odd lump size" );
	}
	if ( length > maxSize ) {
		Error( "LoadBspFile: buffer for lump %i is too small (%i < %i)", lump, maxSize, length );
	}

	memcpy( dest, (byte *)header + ofs, length );

	return length / size;
}

/*
=============
LoadBSPFile
=============
*/
void	LoadBSPFile( const char *filename ) {
	dheader_t	*header;
	byte		bigEndian;

	// load the file header
	if ( LoadFile( filename, (void **)&header ) < 0 ) {
		Error( "Could not load file '%s'\n", filename );
	}

	// swap the header
	SwapBlock( (int *)header, sizeof( dheader_t ) );

	bigEndian = qfalse;
	if ( header->ident != BSP_IDENT ) {
		if ( header->ident == LongSwap( BSP_IDENT ) ) {
			Swap_InitBigEndian();
			SwapBlock( (int *)header, sizeof( dheader_t ) );
			Swap_Init();
			bigEndian = qtrue;
		} else {
			Error( "%s is not a IBSP file", filename );
		}
	}
	if ( header->version != BSP_VERSION ) {
		Error( "%s is version %i, not %i", filename, header->version, BSP_VERSION );
	}

	numShaders = CopyLump( header, LUMP_MATERIALS, dshaders, sizeof( dmaterial_t ), sizeof( dshaders ) );
	numLightBytes = CopyLump( header, LUMP_LIGHTBYTES, lightBytes, 1, sizeof( lightBytes ) );
	lightGridPointCount = CopyLump( header, LUMP_LIGHTGRID_ENTRIES, lightGridPoints, sizeof( dlightGridEntry_t ), sizeof( lightGridPoints ) );
	lightGridColorCount = CopyLump( header, LUMP_LIGHTGRID_COLORS, lightGridColors, sizeof( dlightGridColors_t ), sizeof( lightGridColors ) );
	numplanes = CopyLump( header, LUMP_PLANES, dplanes, sizeof( dplane_t ), sizeof( dplanes ) );
	numbrushsides = CopyLump( header, LUMP_BRUSHSIDES, dbrushsides, sizeof( dbrushside_t ), sizeof( dbrushsides ) );
	numbrushes = CopyLump( header, LUMP_BRUSHES, dbrushes, sizeof( dbrush_t ), sizeof( dbrushes ) );
	numTriangleSurfaces = CopyLump( header, LUMP_TRIANGLESOUPS, diskTriSoups, sizeof( dtriangleSoup_t ), sizeof( diskTriSoups ) );
	diskVertCount = CopyLump( header, LUMP_DRAWVERTS, diskGfxVertices, sizeof( DiskGfxVertex ), sizeof( diskGfxVertices ) );
	numDrawIndexes = CopyLump( header, LUMP_DRAWINDICES, drawIndexes, sizeof( drawIndexes[0] ), sizeof( drawIndexes ) );
	numCullGroups = CopyLump( header, LUMP_CULLGROUPS, cullGroups, sizeof( DiskGfxCullGroup ), sizeof( cullGroups ) );
	numCullGroupIndexes = CopyLump( header, LUMP_CULLGROUPINDEXES, cullGroupIndexes, sizeof( cullGroupIndexes[0] ), sizeof( cullGroupIndexes ) );
	shadowVertCount = CopyLump( header, LUMP_SHADOWVERTS, shadowVerts, sizeof( shadowVerts[0] ), sizeof( shadowVerts ) );
	shadowIndexCount = CopyLump( header, LUMP_SHADOWINDICES, shadowIndices, sizeof( shadowIndices[0] ), sizeof( shadowIndices ) );
	shadowClusterCount = CopyLump( header, LUMP_SHADOWCLUSTERS, shadowClusters, sizeof( dshadowCluster_t ), sizeof( shadowClusters ) );
	shadowAabbCount = CopyLump( header, LUMP_SHADOWAABBTREES, shadowAabbTrees, sizeof( dshadowAabbTree_t ), sizeof( shadowAabbTrees ) );
	shadowSourceCount = CopyLump( header, LUMP_SHADOWSOURCES, shadowSources, sizeof( dshadowSource_t ), sizeof( shadowSources ) );
	numPortalVerts = CopyLump( header, LUMP_PORTALVERTS, dportalVerts, sizeof( dportalVerts[0] ), sizeof( dportalVerts ) );
	numOccluders = CopyLump( header, LUMP_OCCLUDERS, doccluders, sizeof( DiskGfxOccluder ), sizeof( doccluders ) );
	numOccluderPlanes = CopyLump( header, LUMP_OCCLUDERPLANES, occluderPlanes, sizeof( occluderPlanes[0] ), sizeof( occluderPlanes ) );
	numOccluderEdges = CopyLump( header, LUMP_OCCLUDEREDGES, doccluderEdges, sizeof( cod_bsp_occluder_edge_t ), sizeof( doccluderEdges ) );
	numOccluderIndexes = CopyLump( header, LUMP_OCCLUDERINDEXES, occluderIndexes, sizeof( occluderIndexes[0] ), sizeof( occluderIndexes ) );
	numAABBTrees = CopyLump( header, LUMP_AABBTREES, daabbtrees, sizeof( DiskGfxAabbTree ), sizeof( daabbtrees ) );
	numCells = CopyLump( header, LUMP_CELLS, dcells, sizeof( DiskGfxCell ), sizeof( dcells ) );
	numPortals = CopyLump( header, LUMP_PORTALS, dportals, sizeof( DiskGfxPortal ), sizeof( dportals ) );
	numnodes = CopyLump( header, LUMP_NODES, dnodes, sizeof( dnode_t ), sizeof( dnodes ) );
	numleafs = CopyLump( header, LUMP_LEAFS, dleafs, sizeof( dleaf_t ), sizeof( dleafs ) );
	numleafbrushes = CopyLump( header, LUMP_LEAFBRUSHES, dleafbrushes, sizeof( dleafbrushes[0] ), sizeof( dleafbrushes ) );
	numleafsurfaces = CopyLump( header, LUMP_LEAFSURFACES, dleafsurfaces, sizeof( dleafsurfaces[0] ), sizeof( dleafsurfaces ) );
	collisionVertCount = CopyLump( header, LUMP_COLLISIONVERTS, collisionVerts, sizeof( dcollisionVert_t ), sizeof( collisionVerts ) );
	collisionEdgeCount = CopyLump( header, LUMP_COLLISIONEDGES, collisionEdges, sizeof( dcollisionEdge_t ), sizeof( collisionEdges ) );
	collisionTriCount = CopyLump( header, LUMP_COLLISIONTRIS, collisionTris, sizeof( dcollisionTri_t ), sizeof( collisionTris ) );
	collisionBorderCount = CopyLump( header, LUMP_COLLISIONBORDERS, collisionBorders, sizeof( dcollisionBorder_t ), sizeof( collisionBorders ) );
	collisionPartCount = CopyLump( header, LUMP_COLLISIONPARTITIONS, collisionParts, sizeof( dcollisionPartition_t ), sizeof( collisionParts ) );
	collisionAabbCount = CopyLump( header, LUMP_COLLISIONAABBS, collisionAabbs, sizeof( CollisionAabbTree ), sizeof( collisionAabbs ) );
	nummodels = CopyLump( header, LUMP_MODELS, dmodels, sizeof( dmodel_t ), sizeof( dmodels ) );
	numVisBytes = CopyLump( header, LUMP_VISIBILITY, visBytes, 1, sizeof( visBytes ) );
	entdatasize = CopyLump( header, LUMP_ENTITIES, dEntstring, 1, sizeof( dEntstring ) );
	numPathBytes = CopyLump( header, LUMP_PATHS, dpaths, 1, sizeof( dpaths ) );

	free( header );		// everything has been copied out

	// swap everything
	if ( bigEndian ) {
		SwapBSPFile( qtrue );
	}
}


//============================================================================

/*
=============
AddLump
=============
*/
void AddLump( FILE *bspfile, dheader_t *header, int lumpnum, const void *data, int len ) {
	lump_t *lump;

	lump = &header->lumps[lumpnum];

	if ( !lump->fileofs ) {
		lump->fileofs = LittleLong( ftell( bspfile ) );
	}
	lump->filelen += LittleLong( len );
	SafeWrite( bspfile, data, (len+3)&~3 );
}

/*
=============
WriteBSPFile

Swaps the bsp file in place, so it should not be referenced again
=============
*/
void	WriteBSPFile( const char *filename, int littleEndian ) {
	dheader_t	outheader, *header;
	FILE		*bspfile;
	qboolean	swap;
	DWORD		attributes;
	char		text[1024];

	if ( numnodes != (short)numnodes ) {
		Error( "numnodes is %d, exceeds limit of %d.\n"
			"Blocksize is a possible cause, try increasing it (0 will set it as large as possible).\n"
			"Also, you might try making geometry detail.\n", numnodes, 0x7fff );
	}

	swap = !littleEndian;

	header = &outheader;
	memset( header, 0, sizeof( dheader_t ) );

	if ( swap ) {
		SwapBSPFile( littleEndian );
	}

	bspfile = fopen( filename, "wb" );
	if ( !bspfile ) {
		attributes = GetFileAttributes( filename );
		if ( attributes == 0xffffffff || !( attributes & FILE_ATTRIBUTE_READONLY ) ) {
			Error( "could not open '%s' for writing\n", filename );
		}
		sprintf( text, "could not open '%s' for writing; replace read-only file?", filename );
		if ( MessageBox( NULL, text, "OUTPUT FILE IS READ ONLY", MB_OKCANCEL | MB_ICONQUESTION ) != IDOK ) {
			return;
		}
		SetFileAttributes( filename, attributes & ~FILE_ATTRIBUTE_READONLY );
		bspfile = fopen( filename, "wb" );
		if ( !bspfile ) {
			Error( "could not open '%s' for writing\n", filename );
		}
	}

	header->ident = LittleLong( BSP_IDENT );
	header->version = LittleLong( BSP_VERSION );

	SafeWrite( bspfile, header, sizeof( dheader_t ) );	// overwritten later

	AddLump( bspfile, header, LUMP_MATERIALS, dshaders, numShaders * sizeof( dmaterial_t ) );
	AddLump( bspfile, header, LUMP_LIGHTBYTES, lightBytes, numLightBytes );
	AddLump( bspfile, header, LUMP_LIGHTGRID_ENTRIES, lightGridPoints, lightGridPointCount * sizeof( dlightGridEntry_t ) );
	AddLump( bspfile, header, LUMP_LIGHTGRID_COLORS, lightGridColors, lightGridColorCount * sizeof( dlightGridColors_t ) );
	AddLump( bspfile, header, LUMP_PLANES, dplanes, numplanes * sizeof( dplane_t ) );
	AddLump( bspfile, header, LUMP_BRUSHSIDES, dbrushsides, numbrushsides * sizeof( dbrushside_t ) );
	AddLump( bspfile, header, LUMP_BRUSHES, dbrushes, numbrushes * sizeof( dbrush_t ) );
	AddLump( bspfile, header, LUMP_TRIANGLESOUPS, diskTriSoups, numTriangleSurfaces * sizeof( dtriangleSoup_t ) );
	AddLump( bspfile, header, LUMP_DRAWVERTS, diskGfxVertices, diskVertCount * sizeof( DiskGfxVertex ) );
	AddLump( bspfile, header, LUMP_DRAWINDICES, drawIndexes, numDrawIndexes * sizeof( drawIndexes[0] ) );
	AddLump( bspfile, header, LUMP_CULLGROUPS, cullGroups, numCullGroups * sizeof( DiskGfxCullGroup ) );
	AddLump( bspfile, header, LUMP_CULLGROUPINDEXES, cullGroupIndexes, numCullGroupIndexes * sizeof( cullGroupIndexes[0] ) );
	AddLump( bspfile, header, LUMP_SHADOWVERTS, shadowVerts, shadowVertCount * sizeof( shadowVerts[0] ) );
	AddLump( bspfile, header, LUMP_SHADOWINDICES, shadowIndices, shadowIndexCount * sizeof( shadowIndices[0] ) );
	AddLump( bspfile, header, LUMP_SHADOWCLUSTERS, shadowClusters, shadowClusterCount * sizeof( dshadowCluster_t ) );
	AddLump( bspfile, header, LUMP_SHADOWAABBTREES, shadowAabbTrees, shadowAabbCount * sizeof( dshadowAabbTree_t ) );
	AddLump( bspfile, header, LUMP_SHADOWSOURCES, shadowSources, shadowSourceCount * sizeof( dshadowSource_t ) );
	AddLump( bspfile, header, LUMP_PORTALVERTS, dportalVerts, numPortalVerts * sizeof( dportalVerts[0] ) );
	AddLump( bspfile, header, LUMP_OCCLUDERS, doccluders, numOccluders * sizeof( DiskGfxOccluder ) );
	AddLump( bspfile, header, LUMP_OCCLUDERPLANES, occluderPlanes, numOccluderPlanes * sizeof( occluderPlanes[0] ) );
	AddLump( bspfile, header, LUMP_OCCLUDEREDGES, doccluderEdges, numOccluderEdges * sizeof( cod_bsp_occluder_edge_t ) );
	AddLump( bspfile, header, LUMP_OCCLUDERINDEXES, occluderIndexes, numOccluderIndexes * sizeof( occluderIndexes[0] ) );
	AddLump( bspfile, header, LUMP_AABBTREES, daabbtrees, numAABBTrees * sizeof( DiskGfxAabbTree ) );
	AddLump( bspfile, header, LUMP_CELLS, dcells, numCells * sizeof( DiskGfxCell ) );
	AddLump( bspfile, header, LUMP_PORTALS, dportals, numPortals * sizeof( DiskGfxPortal ) );
	AddLump( bspfile, header, LUMP_NODES, dnodes, numnodes * sizeof( dnode_t ) );
	AddLump( bspfile, header, LUMP_LEAFS, dleafs, numleafs * sizeof( dleaf_t ) );
	AddLump( bspfile, header, LUMP_LEAFBRUSHES, dleafbrushes, numleafbrushes * sizeof( dleafbrushes[0] ) );
	AddLump( bspfile, header, LUMP_LEAFSURFACES, dleafsurfaces, numleafsurfaces * sizeof( dleafsurfaces[0] ) );
	AddLump( bspfile, header, LUMP_COLLISIONVERTS, collisionVerts, collisionVertCount * sizeof( dcollisionVert_t ) );
	AddLump( bspfile, header, LUMP_COLLISIONEDGES, collisionEdges, collisionEdgeCount * sizeof( dcollisionEdge_t ) );
	AddLump( bspfile, header, LUMP_COLLISIONTRIS, collisionTris, collisionTriCount * sizeof( dcollisionTri_t ) );
	AddLump( bspfile, header, LUMP_COLLISIONBORDERS, collisionBorders, collisionBorderCount * sizeof( dcollisionBorder_t ) );
	AddLump( bspfile, header, LUMP_COLLISIONPARTITIONS, collisionParts, collisionPartCount * sizeof( dcollisionPartition_t ) );
	AddLump( bspfile, header, LUMP_COLLISIONAABBS, collisionAabbs, collisionAabbCount * sizeof( CollisionAabbTree ) );
	AddLump( bspfile, header, LUMP_MODELS, dmodels, nummodels * sizeof( dmodel_t ) );
	AddLump( bspfile, header, LUMP_VISIBILITY, visBytes, numVisBytes );
	AddLump( bspfile, header, LUMP_ENTITIES, dEntstring, entdatasize );
	if ( numPathBytes > 0 ) {
		AddLump( bspfile, header, LUMP_PATHS, dpaths, numPathBytes );
	}

	if ( swap ) {
		Swap_InitBigEndian();
		SwapBlock( (int *)header, sizeof( dheader_t ) );
		Swap_Init();
	}

	fseek( bspfile, 0, SEEK_SET );
	SafeWrite( bspfile, header, sizeof( dheader_t ) );
	fclose( bspfile );
}

//============================================================================

/*
=============
PrintLumpUsage
=============
*/
void PrintLumpUsage( const char *name, int count, int size, float percent ) {
	char	countString[16];

	countString[0] = 0;
	if ( count >= 0 ) {
		itoa( count, countString, 10 );
	}
	printf( "%6s %-17s %8i B %6.0f KB %5.1f%%\n", countString, name, size, size / 1024.0f, percent * size );
}

/*
=============
PrintBSPFileSizes

Dumps info about current file
=============
*/
void PrintBSPFileSizes( int fileSize ) {
	float	percent;

	if ( !num_entities ) {
		ParseEntities();
	}

	percent = 100.0f / fileSize;

	PrintLumpUsage( "models", nummodels, nummodels * sizeof( dmodel_t ), percent );
	PrintLumpUsage( "materials", numShaders, numShaders * sizeof( dmaterial_t ), percent );
	PrintLumpUsage( "brushes", numbrushes, numbrushes * sizeof( dbrush_t ), percent );
	PrintLumpUsage( "brushsides", numbrushsides, numbrushsides * sizeof( dbrushside_t ), percent );
	PrintLumpUsage( "planes", numplanes, numplanes * sizeof( dplane_t ), percent );
	PrintLumpUsage( "entdata", num_entities, entdatasize, percent );
	printf( "\n" );
	PrintLumpUsage( "nodes", numnodes, numnodes * sizeof( dnode_t ), percent );
	PrintLumpUsage( "leafs", numleafs, numleafs * sizeof( dleaf_t ), percent );
	PrintLumpUsage( "leafbrushes", numleafbrushes, numleafbrushes * sizeof( dleafbrushes[0] ), percent );
	PrintLumpUsage( "leafsurfaces", numleafsurfaces, numleafsurfaces * sizeof( dleafsurfaces[0] ), percent );
	PrintLumpUsage( "collisionverts", collisionVertCount, collisionVertCount * sizeof( dcollisionVert_t ), percent );
	PrintLumpUsage( "collisionedges", collisionEdgeCount, collisionEdgeCount * sizeof( dcollisionEdge_t ), percent );
	PrintLumpUsage( "collisiontris", collisionTriCount, collisionTriCount * sizeof( dcollisionTri_t ), percent );
	PrintLumpUsage( "collisionborders", collisionBorderCount, collisionBorderCount * sizeof( dcollisionBorder_t ), percent );
	PrintLumpUsage( "collisionparts", collisionPartCount, collisionPartCount * sizeof( dcollisionPartition_t ), percent );
	PrintLumpUsage( "collisionaabbs", collisionAabbCount, collisionAabbCount * sizeof( CollisionAabbTree ), percent );
	PrintLumpUsage( "drawverts", diskVertCount, diskVertCount * sizeof( DiskGfxVertex ), percent );
	PrintLumpUsage( "drawindexes", numDrawIndexes, numDrawIndexes * sizeof( drawIndexes[0] ), percent );
	PrintLumpUsage( "trianglesoups", numTriangleSurfaces, numTriangleSurfaces * sizeof( dtriangleSoup_t ), percent );
	PrintLumpUsage( "shadowverts", shadowVertCount, shadowVertCount * sizeof( shadowVerts[0] ), percent );
	PrintLumpUsage( "shadowindices", shadowIndexCount, shadowIndexCount * sizeof( shadowIndices[0] ), percent );
	PrintLumpUsage( "shadowclusters", shadowClusterCount, shadowClusterCount * sizeof( dshadowCluster_t ), percent );
	PrintLumpUsage( "shadowaabbtrees", shadowAabbCount, shadowAabbCount * sizeof( dshadowAabbTree_t ), percent );
	PrintLumpUsage( "shadowsources", shadowSourceCount, shadowSourceCount * sizeof( dshadowSource_t ), percent );
	PrintLumpUsage( "lightmaps", numLightBytes / ( 512 * 512 * 16 ), numLightBytes, percent );
	PrintLumpUsage( "light grid hash", lightGridPointCount, lightGridPointCount * sizeof( dlightGridEntry_t ), percent );
	PrintLumpUsage( "light grid values", lightGridColorCount, lightGridColorCount * sizeof( dlightGridColors_t ), percent );
	PrintLumpUsage( "lights", numLights, numLights * 72, percent );
	PrintLumpUsage( "visibility", -1, numVisBytes, percent );
	PrintLumpUsage( "portalverts", numPortalVerts, numPortalVerts * sizeof( dportalVerts[0] ), percent );
	PrintLumpUsage( "occluders", numOccluders, numOccluders * sizeof( DiskGfxOccluder ), percent );
	PrintLumpUsage( "occluderplanes", numOccluderPlanes, numOccluderPlanes * sizeof( occluderPlanes[0] ), percent );
	PrintLumpUsage( "occluderedges", numOccluderEdges, numOccluderEdges * sizeof( cod_bsp_occluder_edge_t ), percent );
	PrintLumpUsage( "occluderindexes", numOccluderIndexes, numOccluderIndexes * sizeof( occluderIndexes[0] ), percent );
	PrintLumpUsage( "aabbtrees", numAABBTrees, numAABBTrees * sizeof( DiskGfxAabbTree ), percent );
	PrintLumpUsage( "cells", numCells, numCells * sizeof( DiskGfxCell ), percent );
	PrintLumpUsage( "portals", numPortals, numPortals * sizeof( DiskGfxPortal ), percent );
	PrintLumpUsage( "cullgroups", numCullGroups, numCullGroups * sizeof( DiskGfxCullGroup ), percent );
	PrintLumpUsage( "cullgroupindexes", numCullGroupIndexes, numCullGroupIndexes * sizeof( cullGroupIndexes[0] ), percent );
	printf( "\n" );
	PrintLumpUsage( "paths", numPathBytes != 0, numPathBytes, percent );
}


//============================================

/*
=============
StripTrailing
=============
*/
void StripTrailing( char *e ) {
	char	*s;

	s = e + strlen(e)-1;
	while (s >= e && *s <= 32)
	{
		*s = 0;
		s--;
	}
}

/*
=================
ParseEpair
=================
*/
epair_t *ParseEpair( char *key, char **data_p ) {
	epair_t	*e;
	char	*value;

	e = malloc( sizeof(epair_t) );
	memset( e, 0, sizeof(epair_t) );

	if ( strlen(key) >= MAX_KEY-1 ) {
		Error ("ParseEpair: token too long");
	}
	if ( key[strlen(key) - 2] == '\\' ) {
		Error( "ParseEpair: key '%s' ends with a '\\'\n", key );
	}
	if ( strchr( key, '\n' ) || strchr( key, '\r' ) ) {
		Error( "ParseEpair: key '%s' contains a newline character\n", key );
	}
	if ( strchr( key, '"' ) ) {
		Error( "ParseEpair: key '%s' contains a \" character, will cause parsing errors\n", key );
	}
	e->key = copystring( key );

	value = Com_ParseOnLine( (const char **)data_p );
	if ( strlen(value) >= MAX_VALUE-1 ) {
		Error ("ParseEpair: token too long");
	}
	if ( value[strlen(value) - 2] == '\\' ) {
		Error( "ParseEpair: value '%s' ends with a '\\'\n", value );
	}
	if ( strchr( value, '\n' ) || strchr( value, '\r' ) ) {
		Error( "ParseEpair: value '%s' contains a newline character (use of '\\' at end of value?)\n", value );
	}
	if ( strchr( value, '"' ) ) {
		Error( "ParseEpair: value '%s' contains a \" character, will cause parsing errors\n", value );
	}
	e->value = copystring( value );

	// strip trailing spaces that sometimes get accidentally
	// added in the editor
	StripTrailing( e->key );
	StripTrailing( e->value );

	return e;
}


/*
================
ParseEntity
================
*/
qboolean	ParseEntity( char **data_p ) {
	char		*token;
	epair_t		*e;
	entity_t	*mapent;

	token = Com_Parse( (const char **)data_p );
	if ( !token[0] ) {
		return qfalse;
	}
	if ( strcmp( token, "{" ) ) {
		Error( "ParseEntity: { not found" );
	}
	if ( num_entities == MAX_MAP_ENTITIES ) {
		Error( "num_entities == MAX_MAP_ENTITIES" );
	}
	mapent = &entities[num_entities];
	num_entities++;

	do {
		token = Com_Parse( (const char **)data_p );
		if ( !token[0] ) {
			Error( "ParseEntity: EOF without closing brace" );
		}
		if ( !strcmp( token, "}" ) ) {
			break;
		}
		e = ParseEpair( token, data_p );
		e->next = mapent->epairs;
		mapent->epairs = e;
	} while (1);

	return qtrue;
}

/*
================
ParseEntities

Parses the dentdata string into entities
================
*/
void ParseEntities( void ) {
	char	*data;

	num_entities = 0;
	Com_BeginParseSession( "LUMP_ENTITIES" );
	data = dEntstring;
	while ( ParseEntity( &data ) ) {
	}
}


/*
================
UnparseEntities

Generates the dentdata string from all the entities
This allows the utilities to add or remove key/value pairs
to the data created by the map editor.
================
*/
#line 1356
void UnparseEntities( void ) {
	char	*buf, *end;
	epair_t	*ep;
	char	line[2048];
	int		i;
	char	key[1024], value[1024];

	buf = dEntstring;
	end = buf;
	*end = 0;

	for (i=0 ; i<num_entities ; i++) {
		ep = entities[i].epairs;
		if ( !ep ) {
			continue;	// ent got removed
		}

		strcat (end,"{\n");
		end += 2;

		for ( ep = entities[i].epairs ; ep ; ep=ep->next ) {
			strcpy (key, ep->key);
			StripTrailing (key);
			strcpy (value, ep->value);
			StripTrailing (value);

			sprintf (line, "\"%s\" \"%s\"\n", key, value);
			strcat (end, line);
			end += strlen(line);
		}
		strcat (end,"}\n");
		end += 2;

		assert( end == buf + strlen( buf ) );
		if (end > buf + MAX_MAP_ENTSTRING) {
			Error ("Entity string buffer overflow.  This is caused by too many entities and/or too many key pairs.  Max may need to be increased.");
		}
	}
	entdatasize = end - buf + 1;
}

/*
=============
UnparseEntitiesWithOrigins
=============
*/
void UnparseEntitiesWithOrigins( void ) {
	char	*buf, *end;
	epair_t	*ep, *first;
	char	line[2048];
	int		i;
	char	key[1024], value[1024];
	char	origin[32], search[256], originCopy[256];
	int		length = 0;
	char	*found;
	int		j;
	epair_t	*originPair;

	for (i=0 ; i<num_entities ; i++) {
		first = entities[i].epairs;
		if ( !first ) {
			continue;
		}
		for ( ep = first ; ep ; ep=ep->next ) {
			if ( !strstr( ep->key, "model" ) || !strstr( ep->value, "*" ) ) {
				continue;
			}
			strcpy (key, ep->key);
			StripTrailing (key);
			strcpy (value, ep->value);
			StripTrailing (value);
			sprintf( search, "\"%s\" \"%s\"\n\"origin\" ", key, value );
			found = strstr( dEntstring, search );
			if ( found ) {
				break;
			}
		}
		if ( !ep ) {
			continue;
		}
		length = strlen( search ) + 1;
		memset( origin, 0, sizeof( origin ) );
		j = 0;
		while ( found[length + j] != '"' ) {
			origin[j] = found[length + j];
			j++;
			originCopy[j] = found[length + j];
		}
		originPair = malloc( sizeof( *originPair ) );
		originPair->next = entities[i].epairs->next;
		entities[i].epairs->next = originPair;
		originPair->key = copystring( "origin" );
		originPair->value = copystring( origin );
	}

	buf = dEntstring;
	end = buf;
	*end = 0;

	for (i=0 ; i<num_entities ; i++) {
		ep = entities[i].epairs;
		if ( !ep ) {
			continue;	// ent got removed
		}

		strcat (end,"{\n");
		end += 2;

		for ( ep = entities[i].epairs ; ep ; ep=ep->next ) {
			strcpy (key, ep->key);
			StripTrailing (key);
			strcpy (value, ep->value);
			StripTrailing (value);

			sprintf (line, "\"%s\" \"%s\"\n", key, value);
			strcat (end, line);
			end += strlen(line);
		}
		strcat (end,"}\n");
		end += 2;

		if (end > buf + MAX_MAP_ENTSTRING) {
			Error ("Entity string buffer overflow.  This is caused by too many entities and/or too many key pairs.  Max may need to be increased.");
		}
	}
	entdatasize = end - buf + 1;
}

void PrintEntity( const entity_t *ent ) {
	epair_t	*ep;

	printf ("------- entity %p -------\n", ent);
	for (ep=ent->epairs ; ep ; ep=ep->next) {
		printf( "%s = %s\n", ep->key, ep->value );
	}

}

void 	SetKeyValue( entity_t *ent, const char *key, const char *value ) {
	epair_t	*ep;

	for ( ep=ent->epairs ; ep ; ep=ep->next ) {
		if (!strcmp (ep->key, key) ) {
			free (ep->value);
			ep->value = copystring(value);
			return;
		}
	}
	ep = malloc (sizeof(*ep));
	ep->next = ent->epairs;
	ent->epairs = ep;
	ep->key = copystring(key);
	ep->value = copystring(value);
}

const char 	*ValueForKey( const entity_t *ent, const char *key ) {
	epair_t	*ep;

	for (ep=ent->epairs ; ep ; ep=ep->next) {
		if (!strcmp (ep->key, key) ) {
			return ep->value;
		}
	}
	return "";
}

vec_t	FloatForKey( const entity_t *ent, const char *key ) {
	const char	*k;

	k = ValueForKey( ent, key );
	return atof(k);
}

void 	GetVectorForKey( const entity_t *ent, const char *key, vec3_t vec ) {
	const char	*k;
	double	v1, v2, v3;
	int		count;

	k = ValueForKey (ent, key);

	// scanf into doubles, then assign, so it is vec_t size independent
	v1 = v2 = v3 = 0;
	count = sscanf (k, "%lf %lf %lf", &v1, &v2, &v3);
	if ( count == 1 || count == 2 ) {
		printf( "WARNING: entity %i: key '%s' with value '%s', when it should be a vector; treating as '%g %g %g'\n",
			ent - entities, key, k, v1, v2, v3 );
	}
	vec[0] = v1;
	vec[1] = v2;
	vec[2] = v3;
}

/*
=============
ConvertBSPFile
=============
*/
void ConvertBSPFile( const char *srcName, const char *dstName, int littleEndian ) {
	LoadBSPFile( srcName );
	WriteBSPFile( dstName, littleEndian );
}

/*
=============
IsBSPFileBigEndian
=============
*/
byte IsBSPFileBigEndian( const char *filename ) {
	FILE		*f;
	dheader_t	header;
	byte		bigEndian;

	f = SafeOpenRead( filename );
	SafeRead( f, &header, sizeof( header ) );
	bigEndian = qfalse;
	if ( header.ident != BSP_IDENT ) {
		if ( header.ident == LongSwap( BSP_IDENT ) ) {
			bigEndian = qtrue;
		}
	}
	fclose( f );
	return bigEndian;
}

/*
=============
SetFileExtensionRoot
=============
*/
#line 1610
void SetFileExtensionRoot( const char *root ) {
	assert( strlen( root ) + strlen( BSP_EXTENSION_SUFFIX ) < ARRAY_COUNT( bspFileExtension ) );
	assert( strlen( root ) + strlen( PORTAL_EXTENSION_SUFFIX ) < ARRAY_COUNT( prtFileExtension ) );
	assert( strlen( root ) + strlen( POLYFILE_EXTENSION_SUFFIX ) < ARRAY_COUNT( polyFileExtension ) );

	sprintf( bspFileExtension, ".%s" BSP_EXTENSION_SUFFIX, root );
	sprintf( prtFileExtension, ".%s" PORTAL_EXTENSION_SUFFIX, root );
	sprintf( polyFileExtension, ".%s" POLYFILE_EXTENSION_SUFFIX, root );
}

#line 1622
const char *GetBspExtension( void ) {
	assert( bspFileExtension[0] );
	return bspFileExtension;
}

#line 1629
const char *GetPrtExtension( void ) {
	assert( prtFileExtension[0] );
	return prtFileExtension;
}

#line 1636
const char *GetPolyExtension( void ) {
	assert( polyFileExtension[0] );
	return polyFileExtension;
}
int			entdatasize;
