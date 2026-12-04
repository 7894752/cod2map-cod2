/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Foobar; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#ifdef _TTIMOBUILD
#include "qfiles.h"
#include "surfaceflags.h"
#else
#include "../src/qcommon/qfiles.h"
#include "../src/universal/surfaceflags.h"
#endif

extern	int			nummodels;
extern	dmodel_t	dmodels[MAX_MAP_MODELS];

extern	int			numShaders;
extern	dmaterial_t	dshaders[MAX_MAP_MATERIALS];

extern	int			entdatasize;
extern	char		dEntstring[MAX_MAP_ENTSTRING];

extern	int			numleafs;
extern	dleaf_t		dleafs[MAX_MAP_LEAFS];

extern	int			numplanes;
extern	dplane_t	dplanes[MAX_MAP_PLANES];

extern	int			numnodes;
extern	dnode_t		dnodes[MAX_MAP_NODES];

extern	int			numleafsurfaces;
extern	int			dleafsurfaces[MAX_MAP_LEAFFACES];

extern	int			numleafbrushes;
extern	int			dleafbrushes[MAX_MAP_LEAFBRUSHES];

extern	int			numbrushes;
extern	dbrush_t	dbrushes[MAX_MAP_BRUSHES];

extern	int			numbrushsides;
extern	dbrushside_t	dbrushsides[MAX_MAP_BRUSHSIDES];

extern	int			collisionVertCount;
extern	dcollisionVert_t	collisionVerts[MAX_MAP_COLLISIONVERTS];

extern	int			collisionEdgeCount;
extern	dcollisionEdge_t	collisionEdges[MAX_MAP_COLLISIONEDGES];

extern	int			collisionTriCount;
extern	dcollisionTri_t	collisionTris[MAX_MAP_COLLISIONTRIS];

extern	int			collisionBorderCount;
extern	dcollisionBorder_t	collisionBorders[MAX_MAP_COLLISIONBORDERS];

extern	int			collisionPartCount;
extern	dcollisionPartition_t	collisionParts[MAX_MAP_COLLISIONPARTITIONS];

extern	int			collisionAabbCount;
extern	CollisionAabbTree	collisionAabbs[MAX_MAP_COLLISIONAABBS];

extern	int			numLightBytes;
extern	byte		lightBytes[MAX_MAP_LIGHTBYTES];

extern	int			lightGridPointCount;
extern	dlightGridEntry_t	lightGridPoints[MAX_MAP_LIGHTGRID_ENTRIES];

extern	int			lightGridColorCount;
extern	dlightGridColors_t	lightGridColors[MAX_MAP_LIGHTGRID_COLORS];

extern	int			numLights;
extern	dlight_t	dlights[MAX_MAP_LIGHTS];

extern	int			numVisBytes;
extern	byte		visBytes[MAX_MAP_VISIBILITY];

extern	int			numDrawVerts;
extern	dvertex_t	bspVertices[MAX_MAP_DRAW_VERTS];

extern	int			diskVertCount;
extern	DiskGfxVertex	diskGfxVertices[MAX_MAP_DRAW_VERTS];

extern	int			numDrawIndexes;
extern	unsigned short	drawIndexes[MAX_MAP_DRAW_INDICES];

extern	int			numTriangleSurfaces;
extern	dtriangleSoup_t	diskTriSoups[MAX_MAP_TRIANGLE_SURFS];

extern	int			numCullGroups;
extern	DiskGfxCullGroup	cullGroups[MAX_MAP_CULLGROUPS];

extern	int			numCullGroupIndexes;
extern	int			cullGroupIndexes[MAX_MAP_CULLGROUP_INDEXES];

extern	int			shadowVertCount;
extern	vec3_t		shadowVerts[MAX_MAP_SHADOW_VERTS];

extern	int			shadowIndexCount;
extern	unsigned short	shadowIndices[MAX_MAP_SHADOW_INDICES];

extern	int			shadowClusterCount;
extern	dshadowCluster_t	shadowClusters[MAX_MAP_SHADOW_CLUSTERS];

extern	int			shadowAabbCount;
extern	dshadowAabbTree_t	shadowAabbTrees[MAX_MAP_SHADOW_AABBS];

extern	int			shadowSourceCount;
extern	dshadowSource_t	shadowSources[MAX_MAP_SHADOW_SOURCES];

extern	int			numPortalVerts;
extern	vec3_t		dportalVerts[MAX_MAP_PORTAL_VERTS];

extern	int			numOccluders;
extern	DiskGfxOccluder	doccluders[MAX_MAP_OCCLUDERS];

extern	int			numOccluderPlanes;
extern	int			occluderPlanes[MAX_MAP_OCCLUDER_PLANES];

extern	int			numOccluderEdges;
extern	cod_bsp_occluder_edge_t	doccluderEdges[MAX_MAP_OCCLUDER_EDGES];

extern	int			numOccluderIndexes;
extern	unsigned short	occluderIndexes[MAX_MAP_OCCLUDER_INDEXES];

extern	int			numAABBTrees;
extern	DiskGfxAabbTree	daabbtrees[MAX_MAP_AABB_TREES];

extern	int			numCells;
extern	DiskGfxCell	dcells[MAX_MAP_CELLS];

extern	int			numPortals;
extern	DiskGfxPortal	dportals[MAX_MAP_BSP_PORTALS];

extern	int			numPathBytes;
extern	byte		dpaths[MAX_MAP_PATHBYTES];

void	LoadBSPFile( const char *filename );
void	WriteBSPFile( const char *filename, int littleEndian );
void	PrintBSPFileSizes( int fileSize );

//===============


typedef struct epair_s {
	struct epair_s	*next;
	char	*key;
	char	*value;
} epair_t;

typedef struct {
	vec3_t		origin;
	struct bspbrush_s	*brushes;
	struct parseMesh_s	*patches;
	struct terrainSurface_s *terrainSurfaces;	// intermediate terrain meshes, emitted by SubdivideTerrain
	int			firstDrawSurf;
	int			firstTriSurf;	// CoD2: first triangle-soup surface of the entity (0x1C; name guessed)
	epair_t		*epairs;
} entity_t;

extern	int			num_entities;
extern	entity_t	entities[MAX_MAP_ENTITIES];

void	ParseEntities( void );
void	UnparseEntities( void );
void UnparseEntitiesWithOrigins( void );

void 	SetKeyValue( entity_t *ent, const char *key, const char *value );
const char 	*ValueForKey( const entity_t *ent, const char *key );
// will return "" if not present

vec_t	FloatForKey( const entity_t *ent, const char *key );
void 	GetVectorForKey( const entity_t *ent, const char *key, vec3_t vec );


// Cursor-based CoD parser, distinct from the legacy global-token parser.
epair_t *ParseEpair( char *key, char **data_p );

void	PrintEntity( const entity_t *ent );

const char *GetBspExtension( void );
const char *GetPrtExtension( void );
const char *GetPolyExtension( void );
