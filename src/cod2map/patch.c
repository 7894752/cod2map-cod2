#include "../common/q_round.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/q_parse.h"
#include "../src/universal/assertive.h"
#include "terrain_surface.h"


extern int currentEntNum;

void WriteTerrainSurfaceToPolyFile( terrainSurface_t *terrain );
int LightmapPixelExtent( float mins, float maxs );

#define	MAX_TERRAIN_GROUP_INDEXES	0x4000
#define	MAX_TERRAIN_GROUP_VERTS		4096
#define	MAX_TERRAIN_PATCHES			1024
#define	MAX_TERRAIN_SPLITS			32
#define	PATCH_ST_EPSILON			( 0.01f * 0.001f )

/*
=============
PrintCtrl
=============
*/
void PrintCtrl( vec3_t ctrl[9] ) {
	int		i, j;

	for ( i = 0 ; i < 3 ; i++ ) {
		for ( j = 0 ; j < 3 ; j++ ) {
			_printf("(%5.2f %5.2f %5.2f) ", ctrl[i*3+j][0], ctrl[i*3+j][1], ctrl[i*3+j][2] );
		}
		_printf("\n");
	}
}

/*
=============
AllocStackOrHeap
=============
*/
static void *AllocStackOrHeap( int count, int capacity, void *buffer, int elementSize ) {
	if ( count <= capacity ) {
		return buffer;
	}
	return malloc( count * elementSize );
}

/*
=============
FreeStackOrHeap
=============
*/
static void FreeStackOrHeap( void *buffer, void *stackBuffer ) {
	if ( buffer != stackBuffer ) {
		free( buffer );
	}
}

#line 142
/*
=================
ParsePatchVert
=================
*/
static int ParsePatchVert( const char **data_p, const orientation_t *orient, float scale, drawVert_t *patchVert ) {
	vec3_t	xyz;
	int		flags;
	const char	*token;

	assert( patchVert );

	Com_MatchToken( data_p, "v", qfalse );
	xyz[0] = Com_ParseFloatOnLine( data_p );
	xyz[1] = Com_ParseFloatOnLine( data_p );
	xyz[2] = Com_ParseFloatOnLine( data_p );
	ScaledOrientationPosToWorldPos( orient, scale, xyz, patchVert->xyz );

	token = Com_Parse( data_p );
	if ( !strcmp( token, "c" ) ) {
		patchVert->color[2] = Com_ParseIntOnLine( data_p );
		patchVert->color[1] = Com_ParseIntOnLine( data_p );
		patchVert->color[0] = Com_ParseIntOnLine( data_p );
		patchVert->color[3] = Com_ParseIntOnLine( data_p );
	} else {
		Com_UngetToken();
		Byte4SetNativeColor( patchVert->color, 255, 255, 255, 255 );
	}

	Com_MatchToken( data_p, "t", qfalse );
	patchVert->st[0] = Com_ParseFloatOnLine( data_p ) * ( 1.0f / 1024 );
	patchVert->st[1] = Com_ParseFloatOnLine( data_p ) * ( 1.0f / 1024 );
	patchVert->lightmap[0] = Com_ParseFloatOnLine( data_p ) * sampleScale * ( 1.0f / 1024 );
	patchVert->lightmap[1] = Com_ParseFloatOnLine( data_p ) * sampleScale * ( 1.0f / 1024 );

	token = Com_Parse( data_p );
	if ( !strcmp( token, "f" ) ) {
		flags = Com_ParseIntOnLine( data_p );
	} else {
		flags = 0;
		Com_UngetToken();
	}
	return flags;
}
/*
=================
ParsePatch

Creates a parseMesh_t from the patch text
=================
*/
void ParsePatch( const char **data_p, qboolean isTerrain, const orientation_t *orient, float scale, const char *mapName ) {
	int			i, j;
	int			contents, toolFlags;
	parseMesh_t	*pm;
	char		material[MAX_QPATH];
	char		lightmapMaterial[MAX_QPATH];
	mesh_t		m;

	Com_MatchToken( data_p, "{", qfalse );
	contents = ParseContentsFlags( data_p );
	toolFlags = ParseToolFlags( data_p );

	Com_SetSpaceDelimited( qtrue );
	strcpy( material, Com_Parse( data_p ) );
	strcpy( lightmapMaterial, Com_Parse( data_p ) );
	Com_SetSpaceDelimited( qfalse );

	m.width = Com_ParseInt( data_p );
	m.height = Com_ParseInt( data_p );
	Com_ParseInt( data_p );
	m.patchSubdivisions = Com_ParseInt( data_p );
	if ( m.width < 0 || m.width > MAX_PATCH_SIZE || m.height < 0 || m.height > MAX_PATCH_SIZE ) {
		Error( "ParsePatch: bad size %i x %i", m.width, m.height );
	}

	m.verts = malloc( m.width * m.height * sizeof( *m.verts ) );
	m.terrainFlags = malloc( m.width * m.height * sizeof( *m.terrainFlags ) );
	for ( i = 0 ; i < m.width ; i++ ) {
		Com_MatchToken( data_p, "(", qfalse );
		for ( j = 0 ; j < m.height ; j++ ) {
			m.terrainFlags[j * m.width + i] = ParsePatchVert( data_p, orient, scale, &m.verts[j * m.width + i] );
		}
		Com_MatchToken( data_p, ")", qfalse );
	}

	Com_MatchToken( data_p, "}", qfalse );
	Com_MatchToken( data_p, "}", qfalse );

	if ( noCurveBrushes ) {
		return;
	}

	pm = malloc( sizeof( *pm ) );
	memset( pm, 0, sizeof( *pm ) );
	pm->cullgroup = -1;
	pm->shaderInfo = ShaderInfoForShader( material );
	pm->lightmapInfo = ShaderInfoForShader( lightmapMaterial );
	pm->mesh = m;
	pm->isTerrain = isTerrain;
	pm->entitynum = currentEntNum - 1;
	pm->brushnum = entitySourceBrushes;
	pm->mapName = mapName;

	pm->contents = pm->shaderInfo->contents;
	if ( contents & ( CONTENTS_CLIPSHOT | CONTENTS_MISSILECLIP ) ) {
		pm->contents &= ~( CONTENTS_DETAIL | CONTENTS_SOLID );
	}
	if ( contents & CONTENTS_CLIPSHOT ) {
		pm->contents |= CONTENTS_CLIPSHOT;
	}
	if ( contents & CONTENTS_MISSILECLIP ) {
		pm->contents |= CONTENTS_MISSILECLIP;
	}
	if ( contents & CONTENTS_NONCOLLIDING ) {
		pm->contents |= CONTENTS_NONCOLLIDING;
	}
	pm->toolFlags = toolFlags | pm->shaderInfo->toolFlags;

	pm->next = mapent->patches;
	mapent->patches = pm;
}

/*
=============
GrowGroup_r
=============
*/
void GrowGroup_r( int patchNum, int patchCount, const byte *bordering, byte *group ) {
	int		i;
	const byte *row;

	if ( group[patchNum] ) {
		return;
	}
	group[patchNum] = 1;
	row = bordering + patchNum * patchCount;
	for ( i = 0 ; i < patchCount ; i++ ) {
		if ( row[i] ) {
			GrowGroup_r( i, patchCount, bordering, group );
		}
	}
}

/*
=============
ExpandBoundsByEpsilon
=============
*/
static void ExpandBoundsByEpsilon( vec3_t mins, vec3_t maxs, float epsilon ) {
	mins[0] -= epsilon;
	mins[1] -= epsilon;
	mins[2] -= epsilon;
	maxs[0] += epsilon;
	maxs[1] += epsilon;
	maxs[2] += epsilon;
}

#line 304
/*
=============
FindPatchDrawVert
=============
*/
static int FindPatchDrawVert( const drawVert_t *vertex, drawVert_t *verts, int *vertCount ) {
	int		i;

	for ( i = 0 ; i < *vertCount ; i++ ) {
		if ( !VecNCompareCustomEpsilon( verts[i].xyz, vertex->xyz, 0.001f, 3 ) ) {
			continue;
		}
		if ( fabs( verts[i].st[0] - vertex->st[0] ) > PATCH_ST_EPSILON ) {
			continue;
		}
		if ( fabs( verts[i].st[1] - vertex->st[1] ) > PATCH_ST_EPSILON ) {
			continue;
		}
		return i;
	}

	assert( i == *vertCount );
	( *vertCount )++;
	verts[i] = *vertex;
	Vec3Clear( verts[i].normal );
	return i;
}

/*
=============
AddPatchTriangle
=============
*/
static void AddPatchTriangle( drawVert_t *verts, unsigned short *indexes, int *triCount,
							 unsigned short a, unsigned short b, unsigned short c ) {
	vec4_t	plane;
	int		triBase;

	if ( a == b || b == c || c == a ) {
		return;
	}
	if ( !PlaneFromPoints( plane, verts[a].xyz, verts[b].xyz, verts[c].xyz ) ) {
		return;
	}

	Vec3Add( plane, verts[a].normal, verts[a].normal );
	Vec3Add( plane, verts[b].normal, verts[b].normal );
	Vec3Add( plane, verts[c].normal, verts[c].normal );

	triBase = *triCount * 3;
	indexes[triBase + 0] = a;
	indexes[triBase + 1] = b;
	indexes[triBase + 2] = c;
	( *triCount )++;
}

/*
=============
TriangulatePatch
=============
*/
static void TriangulatePatch( parseMesh_t *patch, int *triCount, int *vertCount, drawVert_t *verts, unsigned short *indexes ) {
	unsigned short	vertexMap[MAX_EXPANDED_AXIS * MAX_EXPANDED_AXIS];
	int				i, j, k, count, nextRow;

	*triCount = 0;
	*vertCount = 0;
	count = patch->mesh.width * patch->mesh.height;
	for ( i = 0 ; i < count ; i++ ) {
		vertexMap[i] = FindPatchDrawVert( &patch->mesh.verts[i], verts, vertCount );
	}

	for ( i = 0 ; i < patch->mesh.height - 1 ; i++ ) {
		for ( j = 0 ; j < patch->mesh.width - 1 ; j++ ) {
			k = i * patch->mesh.width + j;
			nextRow = k + patch->mesh.width;
			if ( patch->mesh.terrainFlags[k] & 1 ) {
				AddPatchTriangle( verts, indexes, triCount, vertexMap[k], vertexMap[nextRow + 1], vertexMap[k + 1] );
				AddPatchTriangle( verts, indexes, triCount, vertexMap[nextRow + 1], vertexMap[k], vertexMap[nextRow] );
			} else {
				AddPatchTriangle( verts, indexes, triCount, vertexMap[k], vertexMap[nextRow], vertexMap[k + 1] );
				AddPatchTriangle( verts, indexes, triCount, vertexMap[k + 1], vertexMap[nextRow], vertexMap[nextRow + 1] );
			}
		}
	}

	for ( i = 0 ; i < *vertCount ; i++ ) {
		Vec3Normalize( verts[i].normal );
	}
}

/*
=============
PatchGroupCompare
=============
*/
int PatchGroupCompare( const void *a, const void *b ) {
	const parseMesh_t	*pm1, *pm2;

	pm1 = *(const parseMesh_t **)a;
	pm2 = *(const parseMesh_t **)b;
	if ( pm1->contents != pm2->contents ) {
		return pm1->contents - pm2->contents;
	}
	if ( pm1->toolFlags != pm2->toolFlags ) {
		return pm1->toolFlags - pm2->toolFlags;
	}
	if ( pm1->shaderInfo != pm2->shaderInfo ) {
		return pm1->shaderInfo - pm2->shaderInfo;
	}
	if ( pm1->lightmapInfo != pm2->lightmapInfo ) {
		return pm1->lightmapInfo - pm2->lightmapInfo;
	}
	return pm1->cullgroup - pm2->cullgroup;
}

static void RecenterPatchTexCoords( mapDrawSurface_t *ds );

/*
=============
DrawSurfaceForTerrain
=============
*/
mapDrawSurface_t *DrawSurfaceForTerrain( terrainSurface_t *terrain ) {
	mapDrawSurface_t	*ds;
	int					i;

	ds = AllocDrawSurf();
	ds->entitynum = -1;
	ds->brushnum = -1;
	ds->mapName = "";
	ds->mtlTex = terrain->shaderInfo;
	ds->lightmapInfo = terrain->lightmapInfo;
	ds->contents = terrain->contents;
	ds->toolFlags = terrain->toolFlags;
	ds->mapBrush = NULL;
	ds->side = NULL;
	ds->triangleSoup = qtrue;

	ds->indexCount = terrain->numIndexes;
	ds->indexes = malloc( ds->indexCount * sizeof( *ds->indexes ) );
	for ( i = 0 ; i < ds->indexCount ; i++ ) {
		ds->indexes[i] = terrain->indexes[i];
	}

	ds->vertCount = terrain->numVerts;
	ds->verts = malloc( ds->vertCount * sizeof( *ds->verts ) );
	memcpy( ds->verts, terrain->verts, ds->vertCount * sizeof( *ds->verts ) );

	RecenterPatchTexCoords( ds );

	ds->lightmapNum = LIGHTMAP_NONE;
	ds->fogNum = -1;
	ds->cullgroup = terrain->cullgroup;

	return ds;
}

#line 478
/*
=============
SubdivideTerrain

Splits a terrain mesh until each piece fits in one lightmap
=============
*/
void SubdivideTerrain( entity_t *entity, drawVert_t *verts, int vertCount, unsigned short *indexes, int triCount, parseMesh_t *patch ) {
	vec3_t				mins, maxs, size;
	vec2_t				lmapMins, lmapMaxs;
	int					i, grid;
	int					width, height;
	int					axis, splitCount;
	float				splitStep, centroid;
	unsigned short		i0, i1, i2;
	unsigned short		*map, *out;
	int					usedGridCount;
	unsigned short		*vertexMap[MAX_TERRAIN_SPLITS];
	unsigned short		*splitIndexes[MAX_TERRAIN_SPLITS];
	drawVert_t			*splitVerts[MAX_TERRAIN_SPLITS];
	unsigned short		splitTriCount[MAX_TERRAIN_SPLITS];
	unsigned short		splitVertCount[MAX_TERRAIN_SPLITS];
	terrainSurface_t	*terrain;

	ClearBounds( mins, maxs );
	ClearBounds2D( lmapMins, lmapMaxs );
	for ( i = 0 ; i < vertCount ; i++ ) {
		AddPointToBounds( verts[i].xyz, mins, maxs );
		AddPointToBounds2D( verts[i].lightmap, lmapMins, lmapMaxs );
	}
	ExpandBoundsByEpsilon( mins, maxs, 0.1f );
	Vec3Sub( maxs, mins, size );

	width = LightmapPixelExtent( lmapMins[0], lmapMaxs[0] );
	height = LightmapPixelExtent( lmapMins[1], lmapMaxs[1] );
	if ( width > LIGHTMAP_SIZE || height > LIGHTMAP_SIZE ) {
		axis = Vec3MajorAxis( size );
		splitCount = ceil( ( width > height ? width : height ) * ( 1.0f / ( LIGHTMAP_SIZE - 40 ) ) );
		if ( splitCount ) {
			assert( splitCount >= 2 );
			splitStep = splitCount / size[axis];
			assert( splitStep > 0 );

#line 523
			if ( (unsigned)splitCount > MAX_TERRAIN_SPLITS ) {
				Error( "terrain mesh exceeded maximum lightmap splits (%i > %i)\n", splitCount, MAX_TERRAIN_SPLITS );
			}

			for ( grid = 0 ; grid < splitCount ; grid++ ) {
				splitVertCount[grid] = 0;
				splitTriCount[grid] = 0;
				splitIndexes[grid] = malloc( triCount * 3 * sizeof( *indexes ) );
				splitVerts[grid] = malloc( vertCount * sizeof( *verts ) );
				vertexMap[grid] = malloc( vertCount * sizeof( *vertexMap[grid] ) );
				memset( vertexMap[grid], 0xff, vertCount * sizeof( *vertexMap[grid] ) );
			}

			usedGridCount = 0;

			for ( i = 0 ; i < triCount ; i++ ) {
				i0 = indexes[i * 3 + 0];
				i1 = indexes[i * 3 + 1];
				i2 = indexes[i * 3 + 2];

				centroid = ( verts[i0].xyz[axis] + verts[i1].xyz[axis] + verts[i2].xyz[axis] ) * ( 1.0f / 3 );
				grid = floor( ( centroid - mins[axis] ) * splitStep );

				assertMsg( grid >= 0 && grid < splitCount, va( "%g %g %g -> %i", centroid, mins[axis], splitStep, grid ) );

				assert( i0 < vertCount );
				assert( i1 < vertCount );
				assert( i2 < vertCount );

#line 553
				map = vertexMap[grid];

				if ( map[i0] == 0xffff ) {
					map[i0] = splitVertCount[grid];
					splitVerts[grid][splitVertCount[grid]] = verts[i0];
					splitVertCount[grid]++;
				}

				if ( map[i1] == 0xffff ) {
					map[i1] = splitVertCount[grid];
					splitVerts[grid][splitVertCount[grid]] = verts[i1];
					splitVertCount[grid]++;
				}

				if ( map[i2] == 0xffff ) {
					map[i2] = splitVertCount[grid];
					splitVerts[grid][splitVertCount[grid]] = verts[i2];
					splitVertCount[grid]++;
				}

				assert( splitVertCount[grid] <= vertCount );

				out = &splitIndexes[grid][3 * splitTriCount[grid]];
				out[0] = map[i0];
				out[1] = map[i1];
				out[2] = map[i2];
				if ( !splitTriCount[grid] ) {
					usedGridCount++;
				}
				splitTriCount[grid]++;
			}

			for ( grid = 0 ; grid < splitCount ; grid++ ) {
				if ( usedGridCount > 1 ) {
					SubdivideTerrain( entity, splitVerts[grid], splitVertCount[grid], splitIndexes[grid], splitTriCount[grid], patch );
				}
				free( splitIndexes[grid] );
				free( splitVerts[grid] );
				free( vertexMap[grid] );
			}
			if ( usedGridCount > 1 ) {
				return;
			}
		}
	}

	terrain = malloc( sizeof( *terrain ) );
	terrain->next = entity->terrainSurfaces;
	entity->terrainSurfaces = terrain;
	terrain->shaderInfo = patch->shaderInfo;
	terrain->lightmapInfo = patch->lightmapInfo;
	terrain->contents = patch->contents;
	terrain->toolFlags = patch->toolFlags;
	terrain->cullgroup = patch->cullgroup;
	terrain->numVerts = vertCount;
	terrain->verts = malloc( vertCount * sizeof( *terrain->verts ) );
	memcpy( terrain->verts, verts, terrain->numVerts * sizeof( *terrain->verts ) );
	terrain->numIndexes = 3 * triCount;
	terrain->indexes = malloc( terrain->numIndexes * sizeof( *terrain->indexes ) );
	memcpy( terrain->indexes, indexes, terrain->numIndexes * sizeof( *terrain->indexes ) );

	if ( ( terrain->shaderInfo->surfaceFlags & SURF_NODRAW ) && !( terrain->shaderInfo->surfaceFlags & SURF_NOCASTSHADOW ) ) {
		WriteTerrainSurfaceToPolyFile( terrain );
	}
	DrawSurfaceForTerrain( terrain );
}

/*
=============
EmitTerrainPatchGroup
=============
*/
void EmitTerrainPatchGroup( entity_t *entity, parseMesh_t **patches, int patchCount ) {
	unsigned short	indexBuffer[MAX_TERRAIN_GROUP_INDEXES];
	drawVert_t		vertexBuffer[MAX_TERRAIN_GROUP_VERTS];
	unsigned short	*indexes;
	drawVert_t		*verts;
	int				triCount, vertCount, i, width, height;

	triCount = 0;
	vertCount = 0;
	for ( i = 0 ; i < patchCount ; i++ ) {
		height = patches[i]->mesh.height;
		width = patches[i]->mesh.width;
		triCount += ( width - 1 ) * ( 2 * height - 2 );
		vertCount += width * height;
	}

	AllocStackOrHeap( triCount, MAX_TERRAIN_GROUP_INDEXES, indexBuffer, sizeof( indexBuffer[0] ) );
	indexes = AllocStackOrHeap( 3 * triCount, MAX_TERRAIN_GROUP_INDEXES, indexBuffer, sizeof( indexBuffer[0] ) );
	verts = AllocStackOrHeap( vertCount, MAX_TERRAIN_GROUP_VERTS, vertexBuffer, sizeof( vertexBuffer[0] ) );
	for ( i = 0 ; i < patchCount ; i++ ) {
		TriangulatePatch( patches[i], &triCount, &vertCount, verts, indexes );
		SubdivideTerrain( entity, verts, vertCount, indexes, triCount, patches[i] );
	}
	FreeStackOrHeap( indexes, indexBuffer );
	FreeStackOrHeap( verts, vertexBuffer );
}

#line 707
/*
=============
ProcessTerrainPatches
=============
*/
void ProcessTerrainPatches( entity_t *entity ) {
	parseMesh_t	*stackPatches[MAX_TERRAIN_PATCHES];
	parseMesh_t	**patches;
	parseMesh_t	*patch;
	int			terrainCount, i, groupStart, groupSize;

	terrainCount = 0;
	for ( patch = entity->patches ; patch ; patch = patch->next ) {
		if ( patch->isTerrain ) {
			terrainCount++;
		}
	}
	assert( terrainCount >= 0 );
	if ( !terrainCount ) {
		return;
	}

	patches = AllocStackOrHeap( terrainCount, MAX_TERRAIN_PATCHES, stackPatches, sizeof( stackPatches[0] ) );
	terrainCount = 0;
	for ( patch = entity->patches ; patch ; patch = patch->next ) {
		if ( patch->isTerrain ) {
			patches[terrainCount++] = patch;
		}
	}
	qsort( patches, terrainCount, sizeof( patches[0] ), PatchGroupCompare );

	groupStart = 0;
	groupSize = 1;
	for ( i = 1 ; i < terrainCount ; i++ ) {
		if ( PatchGroupCompare( &patches[i - 1], &patches[i] ) ) {
			EmitTerrainPatchGroup( entity, &patches[groupStart], groupSize );
			groupStart = i;
			groupSize = 1;
		} else {
			groupSize++;
		}
	}
	EmitTerrainPatchGroup( entity, &patches[groupStart], groupSize );
	FreeStackOrHeap( patches, stackPatches );
}

/*
=====================
PatchMapDrawSurfs

Any patches that share an edge need to choose their
level of detail as a unit, otherwise the edges would
pull apart.
=====================
*/
void PatchMapDrawSurfs( entity_t *e ) {
	parseMesh_t			*pm;
	parseMesh_t			*check, *scan;
	mapDrawSurface_t	*ds;
	int					patchCount, groupCount;
	int					i, j, k, l, c1, c2;
	drawVert_t			*v1, *v2;
	vec3_t				bounds[2];
	byte				*bordering;
	parseMesh_t			*meshes[MAX_MAP_DRAW_SURFS];
	qboolean			grouped[MAX_MAP_DRAW_SURFS];
	byte				group[MAX_MAP_DRAW_SURFS];

	qprintf( "----- PatchMapDrawSurfs -----\n" );

	patchCount = 0;
	for ( pm = e->patches ; pm ; pm = pm->next  ) {
		if ( pm->isTerrain ) {
			continue;
		}
		meshes[patchCount] = pm;
		patchCount++;
	}

	if ( !patchCount ) {
		return;
	}
	bordering = malloc( patchCount * patchCount );
	memset( bordering, 0, patchCount * patchCount );

	// build the bordering matrix
	for ( k = 0 ; k < patchCount ; k++ ) {
		bordering[k*patchCount+k] = 1;

		for ( l = k+1 ; l < patchCount ; l++ ) {
			check = meshes[k];
			scan = meshes[l];
			c1 = scan->mesh.width * scan->mesh.height;
			v1 = scan->mesh.verts;

			for ( i = 0 ; i < c1 ; i++, v1++ ) {
				c2 = check->mesh.width * check->mesh.height;
				v2 = check->mesh.verts;
				for ( j = 0 ; j < c2 ; j++, v2++ ) {
					if ( fabs( v1->xyz[0] - v2->xyz[0] ) < 1.0
						&& fabs( v1->xyz[1] - v2->xyz[1] ) < 1.0
						&& fabs( v1->xyz[2] - v2->xyz[2] ) < 1.0 ) {
						break;
					}
				}
				if ( j != c2 ) {
					break;
				}
			}
			if ( i != c1 ) {
				// we have a connection
				bordering[k*patchCount+l] =
				bordering[l*patchCount+k] = 1;
			} else {
				// no connection
				bordering[k*patchCount+l] =
				bordering[l*patchCount+k] = 0;
			}

		}
	}

	// build groups
	memset( grouped, 0, sizeof(grouped) );
	groupCount = 0;
	for ( i = 0 ; i < patchCount ; i++ ) {
		if ( !grouped[i] ) {
			groupCount++;
		}

		// recursively find all patches that belong in the same group
		memset( group, 0, patchCount );
		GrowGroup_r( i, patchCount, bordering, group );

		// bound them
		ClearBounds( bounds[0], bounds[1] );
		for ( j = 0 ; j < patchCount ; j++ ) {
			if ( group[j] ) {
				grouped[j] = qtrue;
				scan = meshes[j];
				c1 = scan->mesh.width * scan->mesh.height;
				v1 = scan->mesh.verts;
				for ( k = 0 ; k < c1 ; k++, v1++ ) {
					AddPointToBounds( v1->xyz, bounds[0], bounds[1] );
				}
			}
		}

		// create drawsurf
		scan = meshes[i];
		scan->grouped = qtrue;
		ds = DrawSurfaceForMesh( scan );
		ds->mtlTex = scan->shaderInfo;
		ds->lightmapInfo = scan->lightmapInfo;
		ds->contents = scan->contents;
		ds->toolFlags = scan->toolFlags;
		RecenterPatchTexCoords( ds );
	}

	qprintf( "%5i patches\n", patchCount );
	qprintf( "%5i patch LOD groups\n", groupCount );
}

/*
=============
RecenterPatchTexCoords
=============
*/
static void RecenterPatchTexCoords( mapDrawSurface_t *ds ) {
	float	mins[2], maxs[2];
	int		i;

	if ( !ds || !ds->mtlTex || !ds->mtlTex->centerTexCoords ) {
		return;
	}

	mins[0] = ds->verts[0].st[0];
	mins[1] = ds->verts[0].st[1];
	maxs[0] = ds->verts[0].st[0];
	maxs[1] = ds->verts[0].st[1];
	for ( i = 1 ; i < ds->vertCount ; i++ ) {
		if ( mins[0] > ds->verts[i].st[0] ) {
			mins[0] = ds->verts[i].st[0];
		} else if ( maxs[0] < ds->verts[i].st[0] ) {
			maxs[0] = ds->verts[i].st[0];
		}
		if ( mins[1] > ds->verts[i].st[1] ) {
			mins[1] = ds->verts[i].st[1];
		} else if ( maxs[1] < ds->verts[i].st[1] ) {
			maxs[1] = ds->verts[i].st[1];
		}
	}

	mins[0] = FastFloor( ( maxs[0] + mins[0] ) * 0.5f );
	mins[1] = FastFloor( ( maxs[1] + mins[1] ) * 0.5f );
	for ( i = 0 ; i < ds->vertCount ; i++ ) {
		ds->verts[i].st[0] -= mins[0];
		ds->verts[i].st[1] -= mins[1];
	}
}

/*
================
DrawSurfaceForMesh
================
*/
mapDrawSurface_t *DrawSurfaceForMesh( parseMesh_t *pm ) {
	mapDrawSurface_t	*ds;
	int				i, j;
	mesh_t			*m;
	mesh_t			*copy;
	vec4_t			plane;
	qboolean		planar;

	m = &pm->mesh;

	// to make valid normals for patches with degenerate edges,
	// we need to make a copy of the mesh and put the aproximating
	// points onto the curve
	copy = CopyMesh( m );
	PutMeshOnCurve( *copy );
	MakeMeshNormals( copy );
	for ( j = 0 ; j < m->width ; j++ ) {
		for ( i = 0 ; i < m->height ; i++ ) {
			Vec3Copy( copy->verts[i*m->width+j].normal, m->verts[i*m->width+j].normal );
		}
	}
	planar = GuessMeshPlane( copy, plane );
	FreeMesh( copy );

	ds = AllocDrawSurf();
	ds->entitynum = pm->entitynum;
	ds->brushnum = pm->brushnum;
	ds->mapName = pm->mapName;
	ds->mapBrush = NULL;
	ds->side = NULL;
	ds->contents = pm->contents;
	ds->toolFlags = pm->toolFlags;
	if ( planar ) {
		ds->lightmapPlaneNum = FindFloatPlane( plane, plane[3] );
	}

	ds->patch = qtrue;
	ds->isTerrain = pm->isTerrain;
	ds->planar = planar;
	ds->patchSubdivisions = m->patchSubdivisions;
	ds->patchWidth = m->width;
	ds->patchHeight = m->height;
	ds->vertCount = ds->patchWidth * ds->patchHeight;
	ds->verts = malloc( ds->vertCount * sizeof( *ds->verts ) );
	memcpy( ds->verts, m->verts, ds->vertCount * sizeof( *ds->verts ) );

	ds->lightmapNum = LIGHTMAP_NONE;
	ds->fogNum = -1;
	ds->cullgroup = pm->cullgroup;

	return ds;
}

