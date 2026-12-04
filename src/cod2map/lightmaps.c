#include "../src/universal/com_math.h"

#include "../src/universal/assertive.h"

extern float	brushSmoothAngle;
extern float	curveSmoothAngle;
extern float	terrainSmoothAngle;
const int lightmapBorder = 2;

typedef struct lightmapBlock_s {
	int			lightmapNum;
	int			x, y;
	int			width, height;
	struct lightmapBlock_s	*next, *prev;
} lightmapBlock_t;

typedef struct lightmapRef_s {
	struct lightmapRef_s	*next;
	int			lightmapNum;
} lightmapRef_t;
#include "qbsp.h"
typedef struct {
	mapDrawSurface_t	*surfaces;
	int			numSurfaces;
	int			maxArea;
	lightmapRef_t	*lightmaps;
} lightmapMaterial_t;

typedef enum {
	TOUCH_NONE,
	TOUCH_COMPATIBLY,
	TOUCH_INCOMPATIBLY
} lightmapTouch_t;

/*
 * Dead-code reconstruction (not original source).
 * CoD1 polygon helpers retained as unused static functions. Parsing these
 * definitions affects when the header inline functions are emitted.
 * Their original presence is inferred from diagnostics and object layout.
 */

enum { LIGHTMAP_POLYGON_POINTS = 1024, LIGHTMAP_POLYGON_WORK_POINTS = 1028 };
typedef float lightmapPoint2_t[2];
typedef lightmapPoint2_t lightmapPolygon2_t[LIGHTMAP_POLYGON_WORK_POINTS];

/*
=============
LightmapPolygonAreaAndCentroid
=============
*/
static double LightmapPolygonAreaAndCentroid( float *points, int numPoints, float center[ 2 ] ) {
	double area;
	double centerX;
	double centerY;
	double scale;
	int i;
	int last;
	float edge;
	float sumX, sumY;

	last = numPoints - 1;
	area = ( points[ 2 * ( last - 1 ) + 1 ] - points[ 1 ] ) * points[ 2 * last ]
		+ ( points[ 2 * last + 1 ] - points[ 3 ] ) * points[ 0 ];
	centerX = ( points[ 2 * last ] + points[ 0 ] + points[ 2 ] )
		* ( points[ 2 ] - points[ 2 * last ] ) * points[ 1 ]
		+ ( points[ 2 * ( last - 1 ) ] + points[ 2 * last ] + points[ 0 ] )
		* ( points[ 0 ] - points[ 2 * ( last - 1 ) ] ) * points[ 2 * last + 1 ];
	centerY = ( points[ 3 ] + points[ 2 * last + 1 ] + points[ 1 ] )
		* points[ 0 ] * ( points[ 2 * last + 1 ] - points[ 3 ] )
		+ ( points[ 2 * ( last - 1 ) + 1 ] + points[ 2 * last + 1 ] + points[ 1 ] )
		* points[ 2 * last ] * ( points[ 2 * ( last - 1 ) + 1 ] - points[ 1 ] );

	if ( last > 1 ) {
		i = last - 1;
		do {
			edge = points[ 1 ] - points[ 5 ];
			points += 2;
			area += points[ 0 ] * edge;
			sumX = points[ -2 ] + points[ 2 ];
			sumX += points[ 0 ];
			sumY = points[ -1 ];
			sumY += points[ 3 ];
			sumY += points[ 1 ];
			centerX += sumX
				* ( points[ 2 ] - points[ -2 ] ) * points[ 1 ];
			centerY += sumY
				* points[ 0 ] * edge;
		} while ( --i );
	}

	scale = 1.0 / ( area * 3.0 );
	center[ 0 ] = ( scale * centerX );
	center[ 1 ] = ( scale * centerY );
	return area;
}

/*
=============
ClipLightmapPolygon
=============
*/
static void ClipLightmapPolygon( float *points, int numPoints, int axis, float dist,
	float *frontPoints, int *frontCount, float *backPoints, int *backCount ) {
	int sides[ MAX_POINTS_ON_WINDING ];
	int numFront, numBack;
	float frac;
	float mid[ 2 ];
	float frontDist, backDist;
	int i;
	int previous;
	int j;

	frontDist = dist + 0.001f;
	backDist = dist - 0.001f;
	*frontCount = 0;
	*backCount = 0;
	numFront = 0;
	numBack = 0;
	for ( i = 0; i < numPoints; i++ ) {
		sides[ i ] = SIDE_ON;
		if ( points[ 2 * i + axis ] > frontDist ) {
			sides[ i ] = SIDE_FRONT;
			numFront++;
		}
		else if ( points[ 2 * i + axis ] < backDist ) {
			sides[ i ] = SIDE_BACK;
			numBack++;
		}
	}

	if ( !numBack ) {
		memcpy( frontPoints, points, 2 * sizeof( float ) * numPoints );
		*frontCount = numPoints;
		return;
	}
	if ( !numFront ) {
		memcpy( backPoints, points, 2 * sizeof( float ) * numPoints );
		*backCount = numPoints;
		return;
	}

	previous = numPoints - 1;
	for ( j = 0; j < numPoints; previous = j, j++ ) {
		if ( sides[ previous ] == SIDE_ON ) {
			frontPoints[ 2 * *frontCount ] = points[ 2 * previous ];
			frontPoints[ 2 * *frontCount + 1 ] = points[ 2 * previous + 1 ];
			( *frontCount )++;
			backPoints[ 2 * *backCount ] = points[ 2 * previous ];
			backPoints[ 2 * *backCount + 1 ] = points[ 2 * previous + 1 ];
			( *backCount )++;
			continue;
		}
		else if ( sides[ previous ] == SIDE_FRONT ) {
			frontPoints[ 2 * *frontCount ] = points[ 2 * previous ];
			frontPoints[ 2 * *frontCount + 1 ] = points[ 2 * previous + 1 ];
			( *frontCount )++;
		}
		else if ( sides[ previous ] == SIDE_BACK ) {
			backPoints[ 2 * *backCount ] = points[ 2 * previous ];
			backPoints[ 2 * *backCount + 1 ] = points[ 2 * previous + 1 ];
			( *backCount )++;
		}

		if ( sides[ j ] != SIDE_ON && sides[ j ] != sides[ previous ] ) {
			frac = ( points[ 2 * previous + axis ] - dist )
				/ ( points[ 2 * previous + axis ] - points[ 2 * j + axis ] );
			mid[ 1 - axis ] = points[ 2 * previous + 1 - axis ]
				+ frac * ( points[ 2 * j + 1 - axis ]
				- points[ 2 * previous + 1 - axis ] );
			mid[ axis ] = dist;
			frontPoints[ 2 * *frontCount ] = mid[ 0 ];
			frontPoints[ 2 * *frontCount + 1 ] = mid[ 1 ];
			( *frontCount )++;
			backPoints[ 2 * *backCount ] = mid[ 0 ];
			backPoints[ 2 * *backCount + 1 ] = mid[ 1 ];
			( *backCount )++;
		}
	}

	if ( *frontCount > MAX_POINTS_ON_WINDING || *backCount > MAX_POINTS_ON_WINDING ) {
		Error( "MAX_POINTS_ON_WINDING exceeded on 2d poly\n" );
	}
}

/*
=============
ScanConvertLightmapPolygon
=============
*/
static void ScanConvertLightmapPolygon( int numPoints,
	float *points, int width, int height,
	float xOrigin, float yOrigin, float xStep, float yStep,
	void ( *callback )( int x, int y ) ) {
	float center[ 2 ];
	float x, y;
	int remainingPoly, rowPoly, cellPoly, sparePoly;
	int remainingCount, rowCount, cellCount, nextCount;
	int temp;
	int row, column;

	remainingPoly = 0;
	remainingCount = numPoints;
	rowPoly = 1;
	cellPoly = 2;
	sparePoly = 3;
	y = yOrigin;
	for ( row = 0; row < height; row++ ) {
		if ( row == height - 1 ) {
			rowPoly = remainingPoly;
			rowCount = remainingCount;
		}
		else {
			y += yStep;
			ClipLightmapPolygon( &points[ remainingPoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], remainingCount, 1, y,
				&points[ sparePoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], &nextCount, &points[ rowPoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], &rowCount );
			temp = remainingPoly;
			remainingPoly = sparePoly;
			sparePoly = temp;
			remainingCount = nextCount;
		}

		x = xOrigin;
		for ( column = 0; column < width && rowCount; column++ ) {
			if ( column == width - 1 ) {
				temp = rowPoly;
				rowPoly = cellPoly;
				cellPoly = temp;
				cellCount = rowCount;
			}
			else {
				x += xStep;
				ClipLightmapPolygon( &points[ rowPoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], rowCount, 0, x,
					&points[ sparePoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], &nextCount, &points[ cellPoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], &cellCount );
				temp = rowPoly;
				rowPoly = sparePoly;
				sparePoly = temp;
				rowCount = nextCount;
			}

			if ( cellCount >= 3 &&
				(float) fabs( LightmapPolygonAreaAndCentroid( &points[ cellPoly * ( LIGHTMAP_POLYGON_WORK_POINTS * 2 ) ], cellCount, center ) ) > 0.0f ) {
				callback( column, row );
			}
		}
	}
}
float			sampleScale = 1;
int				numLightmaps = 1;
float			lightmapEfficiency = 0;
qboolean		colorLightmaps = 0;
/*
 * Dead-code reconstruction (not original source).
 * Eight zero bytes separate the lightmap options from the block-list state.
 * Their original declarations are unknown.
 */
int				lightmapUnusedA = 0;
int				lightmapUnusedB = 0;
float			lightmapNormalDotThreshold = 0.9f;
int				c_exactLightmap;
lightmapRef_t	*allowedLmapList;
lightmapMaterial_t	materialGroupSortArray[MAX_MAP_MATERIALS];
int				numSortShaders;
static lightmapBlock_t	*lightmapBlocks = NULL;

/*
=============
AllocLightmapBlock
=============
*/
lightmapBlock_t *AllocLightmapBlock( void ) {
	return malloc( sizeof( lightmapBlock_t ) );
}

/*
=============
FreeLightmapBlock
=============
*/
void AddAllowedLightmap( int lightmapNum );
int FreeAllowedLightmaps( void );
static void AllocateGroupLightmap( lightmapGroup_t *group );
static lightmapGroup_t *BuildLightmapGroups( entity_t *e );
static void SetupLightmapGroups( lightmapGroup_t *groupList );
mapDrawSurface_t *MergeSortLightmapSurfaces( mapDrawSurface_t *head, int n );
static int CompareMaterialGroupsByArea( const void *va, const void *vb );

#line 278
static __inline void FreeLightmapBlock( lightmapBlock_t *block ) {
	if ( block->prev ) {
		block->prev->next = block->next;
	}
	if ( block->next ) {
		block->next->prev = block->prev;
	}
	if ( lightmapBlocks == block ) {
		lightmapBlocks = block->next;
	}
	free( block );
}

#line 418
/*
=============
MergeLightmapBlock
=============
*/
static void MergeLightmapBlock( lightmapBlock_t *block ) {
	lightmapBlock_t	*otherBlock;

restart:
	for ( otherBlock = lightmapBlocks ; otherBlock ; otherBlock = otherBlock->next ) {
		if ( block->lightmapNum != otherBlock->lightmapNum || block == otherBlock ) {
			continue;
		}
		if ( block->x == otherBlock->x ) {
			assert( block->y != otherBlock->y );
			if ( block->width != otherBlock->width ) {
				continue;
			}
			if ( block->y == otherBlock->y + otherBlock->height ) {
				otherBlock->height += block->height;
				FreeLightmapBlock( block );
				block = otherBlock;
				goto restart;
			}
			if ( block->y + block->height == otherBlock->y ) {
				block->height += otherBlock->height;
				FreeLightmapBlock( otherBlock );
				goto restart;
			}
		}
		else if ( block->y == otherBlock->y && block->height == otherBlock->height ) {
			if ( block->x == otherBlock->x + otherBlock->width ) {
				otherBlock->width += block->width;
				FreeLightmapBlock( block );
				block = otherBlock;
				goto restart;
			}
			if ( block->x + block->width == otherBlock->x ) {
				block->width += otherBlock->width;
				FreeLightmapBlock( otherBlock );
				goto restart;
			}
		}
	}
}

/*
=============
SplitLightmapBlock
=============
*/
static void SplitLightmapBlock( lightmapBlock_t *block, int w, int h ) {
	lightmapBlock_t	*newBlock;

	if ( w == block->width ) {
		block->y += h;
		block->height -= h;
		if ( block->height <= 2 ) {
			FreeLightmapBlock( block );
			return;
		}
	}
	else if ( h == block->height ) {
		block->x += w;
		block->width -= w;
		if ( block->width <= 2 ) {
			FreeLightmapBlock( block );
			return;
		}
	}
	else {
		if ( block->width * h < block->height * w ) {
			block->y += h;
			block->height -= h;
			if ( block->width - w <= 2 ) {
				goto merge;
			}
			newBlock = AllocLightmapBlock();
			newBlock->x = block->x + w;
			newBlock->y = block->y - h;
			newBlock->width = block->width - w;
			newBlock->height = h;
		}
		else {
			block->x += w;
			block->width -= w;
			if ( block->height - h <= 2 ) {
				goto merge;
			}
			newBlock = AllocLightmapBlock();
			newBlock->x = block->x - w;
			newBlock->y = block->y + h;
			newBlock->width = w;
			newBlock->height = block->height - h;
		}
		newBlock->lightmapNum = block->lightmapNum;
		newBlock->prev = block;
		newBlock->next = block->next;
		if ( block->next ) {
			block->next->prev = newBlock;
		}
		block->next = newBlock;
		MergeLightmapBlock( newBlock );
	}
merge:
	MergeLightmapBlock( block );
}

/*
=============
AllocBestFitBlock
=============
*/
static qboolean AllocBestFitBlock( int w, int h, int *lightmapNum, int *x,
	int *y, qboolean *rotated, lightmapRef_t *allowed ) {
	lightmapBlock_t	*block, *best;
	lightmapRef_t	*ref;
	int				minSide, remainder, area, dx, dy, temp, rotation;
	qboolean		bestRotated;

	minSide = 0;
	remainder = 0;
	area = 0;
	bestRotated = qfalse;
	best = NULL;

	for ( rotation = 0 ; rotation < 2 ; rotation++ ) {
		for ( block = lightmapBlocks ; block ; block = block->next ) {
			if ( allowed ) {
				for ( ref = allowed ; ref ; ref = ref->next ) {
					if ( block->lightmapNum == allowed->lightmapNum ) {
						break;
					}
				}
				if ( !ref ) {
					continue;
				}
			}
			if ( block->width == w && block->height == h ) {
				goto found;
			}
			if ( block->width == w && block->height > h ) {
				if ( !best || minSide > 0 || remainder < block->height - h ) {
					best = block;
					minSide = 0;
					remainder = block->height - h;
					bestRotated = rotation == 1;
				}
			}
			else if ( block->height == h && block->width > w ) {
				if ( !best || minSide > 0 || remainder < block->width - w ) {
					best = block;
					minSide = 0;
					remainder = block->width - w;
					bestRotated = rotation == 1;
				}
			}
			else if ( block->width > w && block->height > h ) {
				dx = block->width - w;
				dy = block->height - h;
				temp = block->height * dx < block->width * dy ? block->height * dx : block->width * dy;
				if ( !best || ( minSide > 0 && area > temp ) ) {
					best = block;
					minSide = dx < dy ? dx : dy;
					remainder = dx + dy - minSide;
					area = temp;
					bestRotated = rotation == 1;
				}
			}
		}
		if ( w == h ) {
			break;
		}
		temp = h;
		h = w;
		w = temp;
	}
	if ( best ) {
		*lightmapNum = best->lightmapNum;
		*x = best->x;
		*y = best->y;
		*rotated = bestRotated;
		if ( bestRotated ) {
			temp = h;
			h = w;
			w = temp;
		}
		SplitLightmapBlock( best, w, h );
		return qtrue;
	}
	goto failure;

found:
	*lightmapNum = block->lightmapNum;
	*x = block->x;
	*y = block->y;
	*rotated = rotation == 1;
	FreeLightmapBlock( block );
	return qtrue;

failure:
	return qfalse;
}

/*
=============
PrepareNewLightmap
=============
*/
void PrepareNewLightmap( void ) {
	lightmapBlock_t	*block;

	block = AllocLightmapBlock();
	block->lightmapNum = numLightmaps;
	block->width = LIGHTMAP_SIZE;
	block->height = LIGHTMAP_SIZE;
	block->x = 0;
	block->y = 0;
	block->next = lightmapBlocks;
	block->prev = NULL;
	if ( lightmapBlocks ) {
		lightmapBlocks->prev = block;
	}
	lightmapBlocks = block;
	numLightmaps++;
	if ( numLightmaps * LIGHTMAP_SIZE * LIGHTMAP_SIZE * 16 > MAX_MAP_LIGHTBYTES ) {
		Error( "MAX_MAP_LIGHTBYTES (%g MB) exceeded... more than %i lightmaps used\n",
			MAX_MAP_LIGHTBYTES / ( 1024.0 * 1024.0 ), numLightmaps - 1 );
	}
}

/*
=============
AllocLightmapRectangle
=============
*/
qboolean AllocLightmapRectangle( int w, int h, int *lightmapNum, int *x, int *y, qboolean *rotated ) {
	if ( !AllocBestFitBlock( w, h, lightmapNum, x, y, rotated, allowedLmapList ) ) {
		if ( !allowedLmapList || !AllocBestFitBlock( w, h, lightmapNum, x, y, rotated, NULL ) ) {
			PrepareNewLightmap();
			if ( !AllocBestFitBlock( w, h, lightmapNum, x, y, rotated, NULL ) ) {
				return qfalse;
			}
		}
	}
	return qtrue;
}

/*
=============
AddAllowedLightmap
=============
*/
void AddAllowedLightmap( int lightmapNum ) {
	lightmapRef_t	*ref;

	for ( ref = allowedLmapList ; ref ; ref = ref->next ) {
		if ( ref->lightmapNum == lightmapNum ) {
			return;
		}
	}
	ref = malloc( sizeof( *ref ) );
	ref->lightmapNum = lightmapNum;
	ref->next = allowedLmapList;
	allowedLmapList = ref;
}

/*
=============
FreeAllowedLightmaps
=============
*/
int FreeAllowedLightmaps( void ) {
	lightmapRef_t	*next;
	int				count;

	count = 0;
	while ( allowedLmapList ) {
		next = allowedLmapList->next;
		free( allowedLmapList );
		allowedLmapList = next;
		count++;
	}
	return count;
}

/*
=============
LightmapMinPixel
=============
*/
int LightmapMinPixel( float coord ) {
	return floor( coord * LIGHTMAP_SIZE - 0.5f );
}

/*
=============
LightmapMaxPixel
=============
*/
int LightmapMaxPixel( float coord ) {
	return ceil( coord * LIGHTMAP_SIZE + 0.5f );
}

/*
=============
LightmapPixelExtent
=============
*/
int LightmapPixelExtent( float mins, float maxs ) {
	return LightmapMaxPixel( maxs ) - LightmapMinPixel( mins ) + 1;
}

#line 806
/*
=============
SetupGroupLightmapCoords
=============
*/
void SetupGroupLightmapCoords( lightmapGroup_t *group ) {
	mapDrawSurface_t	*ds;
	int					i;
	vec2_t				mins, maxs;
	int					lightmapWidth, lightmapHeight;

	ClearBounds2D( mins, maxs );
	for ( ds = group->firstSurf ; ds ; ds = ds->nextInGroup ) {
		for ( i = 0 ; i < ds->vertCount ; i++ ) {
			AddPointToBounds2D( ds->verts[i].lightmap, mins, maxs );
		}
	}

	lightmapWidth = LightmapPixelExtent( mins[0], maxs[0] );
	lightmapHeight = LightmapPixelExtent( mins[1], maxs[1] );
	sanityCheckWithInt( lightmapWidth > 0, lightmapWidth );
	sanityCheckWithInt( lightmapHeight > 0, lightmapHeight );

#line 830
	mins[0] = LightmapMinPixel( mins[0] ) * ( 1.0f / LIGHTMAP_SIZE );
	mins[1] = LightmapMinPixel( mins[1] ) * ( 1.0f / LIGHTMAP_SIZE );

	for ( ds = group->firstSurf ; ds ; ds = ds->nextInGroup ) {
		sanityCheckWithInt( ds->lightmapWidth == 0, ds->lightmapWidth );
		sanityCheckWithInt( ds->lightmapHeight == 0, ds->lightmapHeight );
		ds->lightmapWidth = lightmapWidth;
		ds->lightmapHeight = lightmapHeight;
		for ( i = 0 ; i < ds->vertCount ; i++ ) {
			Vec2Sub( ds->verts[i].lightmap, mins, ds->verts[i].lightmap );
		}
	}
}

#line 862
/*
=============
AllocateGroupLightmap
=============
*/
static void AllocateGroupLightmap( lightmapGroup_t *group ) {
	mapDrawSurface_t	*ds;
	int					i;
	int					w, h, temp;
	vec2_t				scale;
	int					lightmapNum, x, y;
	qboolean			rotated;
	int					axisS, axisT;
	vec2_t				offset;
	vec2_t				lightmap;

	ds = group->firstSurf;
	if ( ds->lightmapWidth > LIGHTMAP_SIZE ) {
		w = LIGHTMAP_SIZE;
		scale[0] = (float)LIGHTMAP_SIZE / ds->lightmapWidth;
	} else {
		scale[0] = 1.0f;
		w = ds->lightmapWidth;
	}
	if ( ds->lightmapHeight > LIGHTMAP_SIZE ) {
		h = LIGHTMAP_SIZE;
		scale[1] = (float)LIGHTMAP_SIZE / ds->lightmapHeight;
	} else {
		scale[1] = 1.0f;
		h = ds->lightmapHeight;
	}

	c_exactLightmap += w * h;
	if ( !AllocLightmapRectangle( w, h, &lightmapNum, &x, &y, &rotated ) ) {
		Error( "Map %s, Entity %i, brush %i: Lightmap allocation failed", ds->mapName, ds->entitynum, ds->brushnum );
	}

	if ( rotated ) {
		axisS = 1;
		axisT = 0;
		temp = h;
		h = w;
		w = temp;
	} else {
		axisS = 0;
		axisT = 1;
	}

	offset[0] = x * ( 1.0f / LIGHTMAP_SIZE );
	offset[1] = y * ( 1.0f / LIGHTMAP_SIZE );

	for ( ds = group->firstSurf ; ds ; ds = ds->nextInGroup ) {
		ds->lightmapNum = lightmapNum;
		ds->lightmapWidth = w;
		ds->lightmapX = x;
		ds->lightmapY = y;
		ds->lightmapHeight = h;
		for ( i = 0 ; i < ds->vertCount ; i++ ) {
			lightmap[axisS] = scale[0] * ds->verts[i].lightmap[0] + offset[axisS];
			lightmap[axisT] = scale[1] * ds->verts[i].lightmap[1] + offset[axisT];
			Vec2Copy( lightmap, ds->verts[i].lightmap );
			assertWithFloat( ds->verts[i].lightmap[0] >= 0 && ds->verts[i].lightmap[0] <= 1, ds->verts[i].lightmap[0] );
			assertWithFloat( ds->verts[i].lightmap[1] >= 0 && ds->verts[i].lightmap[1] <= 1, ds->verts[i].lightmap[1] );
		}
	}
}

/*
=============
GetPatchCtrlVertsInBounds
=============
*/
static int GetPatchCtrlVertsInBounds( mapDrawSurface_t *ds, const vec3_t mins, const vec3_t maxs, drawVert_t **dvList ) {
	int		x, y;
	int		index;
	int		count;

	count = 0;
	for ( y = 0 ; y < ds->patchHeight ; y += 2 ) {
		for ( x = 0 ; x < ds->patchWidth ; x += 2 ) {
			index = y * ds->patchWidth + x;
			if ( PointInBounds( ds->verts[index].xyz, mins, maxs ) ) {
				dvList[count++] = &ds->verts[index];
			}
		}
	}
	return count;
}

/*
=============
GetDrawVertsInBounds
=============
*/
static int GetDrawVertsInBounds( int vertCount, drawVert_t *verts, const vec3_t mins, const vec3_t maxs, drawVert_t **dvList ) {
	int		i;
	int		count;

	count = 0;
	for ( i = 0 ; i < vertCount ; i++ ) {
		if ( PointInBounds( verts[i].xyz, mins, maxs ) ) {
			dvList[count++] = &verts[i];
		}
	}
	return count;
}

/*
=============
GetSurfaceVertsInBounds
=============
*/
static int GetSurfaceVertsInBounds( mapDrawSurface_t *ds, const vec3_t mins, const vec3_t maxs, drawVert_t **dvList ) {
	if ( ds->patch ) {
		return GetPatchCtrlVertsInBounds( ds, mins, maxs, dvList );
	}
	return GetDrawVertsInBounds( ds->vertCount, ds->verts, mins, maxs, dvList );
}

#line 984
/*
=============
CompareDrawVertLists
=============
*/
static lightmapTouch_t CompareDrawVertLists( int ptCount0, drawVert_t **dvList0, int ptCount1, drawVert_t **dvList1,
										   float normalEpsilon, lightmapTouch_t touchType, vec2_t lmapShift ) {
	int			i, j;
	vec2_t		delta;

	assertWithInt( ptCount0 >= 0, ptCount0 );
	assertWithInt( ptCount1 >= 0, ptCount1 );
	assert( dvList0 );
	assert( dvList1 );
	assertWithInt( touchType == TOUCH_NONE || touchType == TOUCH_COMPATIBLY, touchType );
	assert( lmapShift );

	for ( i = 0 ; i < ptCount0 ; i++ ) {
		for ( j = 0 ; j < ptCount1 ; j++ ) {
			if ( !Vec3CompareEpsilon( dvList0[i]->xyz, dvList1[j]->xyz ) ) {
				continue;
			}
			if ( Vec3Dot( dvList0[i]->normal, dvList1[j]->normal ) < normalEpsilon ) {
				return TOUCH_INCOMPATIBLY;
			}
			Vec2Sub( dvList0[i]->lightmap, dvList1[j]->lightmap, delta );
			if ( touchType == TOUCH_NONE ) {
				touchType = TOUCH_COMPATIBLY;
				lmapShift[0] = ftol( delta[0] * LIGHTMAP_SIZE ) * ( 1.0f / LIGHTMAP_SIZE );
				lmapShift[1] = ftol( delta[1] * LIGHTMAP_SIZE ) * ( 1.0f / LIGHTMAP_SIZE );
			}
			if ( !Vec2CompareCustomEpsilon( delta, lmapShift, 1.0f / ( LIGHTMAP_SIZE * 100 ) ) ) {
				return TOUCH_INCOMPATIBLY;
			}
		}
	}
	return touchType;
}

#line 1026
static lightmapTouch_t CompareSurfaceTouch( mapDrawSurface_t *ds0, mapDrawSurface_t *ds1, float normalEpsilon,
										  lightmapTouch_t touchType, vec2_t lmapShift ) {
	drawVert_t	*dvList[2][0x10000];
	int			ptCount0, ptCount1;

	assertWithInt( ds0->vertCount <= ARRAY_COUNT( dvList[0] ), ds0->vertCount );
	assertWithInt( ds1->vertCount <= ARRAY_COUNT( dvList[1] ), ds1->vertCount );

	ptCount0 = GetSurfaceVertsInBounds( ds0, ds1->mins, ds1->maxs, dvList[0] );
	ptCount1 = GetSurfaceVertsInBounds( ds1, ds0->mins, ds0->maxs, dvList[1] );
	return CompareDrawVertLists( ptCount0, dvList[0], ptCount1, dvList[1], normalEpsilon, touchType, lmapShift );
}

static float GetSmoothEpsilon( mapDrawSurface_t *ds ) {
	if ( ds->patch ) {
		return curveSmoothAngle - 0.001f;
	}
	if ( ds->triangleSoup ) {
		return terrainSmoothAngle - 0.001f;
	}
	return brushSmoothAngle - 0.001f;
}

static lightmapTouch_t CompareSurfaceToGroup( mapDrawSurface_t *ds, lightmapGroup_t *group, lightmapTouch_t touchType, vec2_t lmapShift ) {
	mapDrawSurface_t	*other;
	float				epsilon[2];

	epsilon[0] = GetSmoothEpsilon( ds );
	for ( other = group->firstSurf ; other ; other = other->nextInGroup ) {
		epsilon[1] = GetSmoothEpsilon( other );
		touchType = CompareSurfaceTouch( ds, other, epsilon[0] > epsilon[1] ? epsilon[0] : epsilon[1], touchType, lmapShift );
		if ( touchType == TOUCH_INCOMPATIBLY ) {
			return TOUCH_INCOMPATIBLY;
		}
	}
	return touchType;
}

static lightmapTouch_t CompareGroupToGroup( mapDrawSurface_t *ds, lightmapGroup_t *group, vec2_t lmapShift ) {
	mapDrawSurface_t	*other;
	lightmapTouch_t		touchType;

	touchType = CompareSurfaceToGroup( ds, group, TOUCH_NONE, lmapShift );
	if ( touchType == TOUCH_COMPATIBLY ) {
		for ( other = ds->ownerGroup->firstSurf ; other ; other = other->nextInGroup ) {
			if ( other != ds ) {
				touchType = CompareSurfaceToGroup( other, group, touchType, lmapShift );
				if ( touchType != TOUCH_COMPATIBLY ) {
					break;
				}
			}
		}
	}
	return touchType;
}

#line 1094
/*
=============
CalcDrawSurfBounds
=============
*/
static void CalcDrawSurfBounds( mapDrawSurface_t *ds ) {
	int		i;

	ClearBounds( ds->mins, ds->maxs );
	assert( !ds->patch || ds->vertCount == ds->patchWidth * ds->patchHeight );
	for ( i = 0 ; i < ds->vertCount ; i++ ) {
		AddPointToBounds( ds->verts[i].xyz, ds->mins, ds->maxs );
	}
	ds->mins[0] -= 0.1f;
	ds->mins[1] -= 0.1f;
	ds->mins[2] -= 0.1f;
	ds->maxs[0] += 0.1f;
	ds->maxs[1] += 0.1f;
	ds->maxs[2] += 0.1f;
}

static lightmapGroup_t *AddNewLightmapGroup( mapDrawSurface_t *ds, lightmapGroup_t *nextGroup ) {
	lightmapGroup_t	*group;

	group = malloc( sizeof( *group ) );
	if ( !group ) {
		Error( "AddNewLightmapGroup: Out of memory\n" );
	}
	ds->ownerGroup = group;
	group->firstSurf = ds;
	Vec3Copy( ds->mins, group->mins );
	Vec3Copy( ds->maxs, group->maxs );
	group->prevGroup = NULL;
	group->nextGroup = nextGroup;
	if ( nextGroup ) {
		nextGroup->prevGroup = group;
	}
	return group;
}

#line 1136
static void MergeLightmapGroups( lightmapGroup_t *group0, lightmapGroup_t *group1 ) {
	mapDrawSurface_t	*ds;

	assert( group1->prevGroup );
	group1->prevGroup->nextGroup = group1->nextGroup;
	if ( group1->nextGroup ) {
		group1->nextGroup->prevGroup = group1->prevGroup;
	}
	for ( ds = group1->firstSurf ; ds->nextInGroup ; ds = ds->nextInGroup ) {
		ds->ownerGroup = group0;
	}
	assert( ds );
	ds->ownerGroup = group0;
	ds->nextInGroup = group0->firstSurf;
	group0->firstSurf = group1->firstSurf;
	ExpandBounds( group1->mins, group1->maxs, group0->mins, group0->maxs );
	free( group1 );
}


#line 1154
/*
=============
AddSurfaceToLightmapGroups
=============
*/
lightmapGroup_t *AddSurfaceToLightmapGroups( mapDrawSurface_t *ds, lightmapGroup_t *groupList ) {
	lightmapGroup_t	*group, *nextGroup;
	vec2_t			lmapShift;

	assert( ds->ownerGroup == NULL );
	assert( ds->nextInGroup == NULL );

	CalcDrawSurfBounds( ds );
	groupList = AddNewLightmapGroup( ds, groupList );
	for ( group = groupList ; group ; group = nextGroup ) {
		nextGroup = group->nextGroup;
		if ( group != ds->ownerGroup
			&& BoundsOverlap( ds->mins, ds->maxs, group->mins, group->maxs )
			&& ds->lightmapInfo == group->firstSurf->lightmapInfo
			&& CompareGroupToGroup( ds, group, lmapShift ) == TOUCH_COMPATIBLY ) {
			MergeLightmapGroups( ds->ownerGroup, group );
		}
	}
	return groupList;
}

#line 1189
/*
=============
BuildLightmapGroups
=============
*/
static lightmapGroup_t *BuildLightmapGroups( entity_t *e ) {
	int					i;
	mapDrawSurface_t	*ds;
	lightmapGroup_t		*groupList;

	groupList = NULL;
	for ( i = e->firstDrawSurf ; i < numMapDrawSurfs ; i++ ) {
		ds = &mapDrawSurfs[i];
		sanityCheck( ds->ownerGroup == NULL );
		sanityCheck( ds->nextInGroup == NULL );
		if ( ds->vertCount && ds->mtlTex->hasLightmap ) {
			groupList = AddSurfaceToLightmapGroups( ds, groupList );
		}
	}
	return groupList;
}

#line 1214
/*
=============
SetupLightmapGroups
=============
*/
static void SetupLightmapGroups( lightmapGroup_t *groupList ) {
	lightmapGroup_t	*group;

	for ( group = groupList ; group ; group = group->nextGroup ) {
		SetupGroupLightmapCoords( group );
		sanityCheckWithInt( group->firstSurf->lightmapWidth > 0, group->firstSurf->lightmapWidth );
		sanityCheckWithInt( group->firstSurf->lightmapHeight > 0, group->firstSurf->lightmapHeight );
	}
}

static int CompareLightmapSurfaces( mapDrawSurface_t *a, mapDrawSurface_t *b ) {
	return b->lightmapWidth * b->lightmapHeight - a->lightmapWidth * a->lightmapHeight;
}


/*
=============
MergeSortLightmapSurfaces
=============
*/
mapDrawSurface_t *MergeSortLightmapSurfaces( mapDrawSurface_t *head, int n ) {
	int					leftCount, rightCount, i;
	mapDrawSurface_t	*left, *right, *split;
	mapDrawSurface_t	**tail;

	assert( n > 0 );
	if ( n == 1 ) {
		return head;
	}
	leftCount = n / 2;
	split = head;
	for ( i = 0 ; i < leftCount ; i++ ) {
		split = split->nextOnShader;
	}
	rightCount = n - leftCount;
	left = MergeSortLightmapSurfaces( head, leftCount );
	right = MergeSortLightmapSurfaces( split, rightCount );
	tail = &head;
	while ( leftCount || rightCount ) {
		if ( !leftCount || ( rightCount && CompareLightmapSurfaces( left, right ) > 0 ) ) {
			*tail = right;
			right = right->nextOnShader;
			rightCount--;
		}
		else {
			*tail = left;
			left = left->nextOnShader;
			leftCount--;
		}
		tail = &( *tail )->nextOnShader;
	}
	*tail = NULL;
	return head;
}

/*
=============
CompareMaterialGroupsByArea
=============
*/
static int CompareMaterialGroupsByArea( const void *va, const void *vb ) {
	const lightmapMaterial_t *a = va, *b = vb;
	int difference = b->maxArea - a->maxArea;
	if ( !difference ) return b->numSurfaces - a->numSurfaces;
	return difference;
}

#line 1307
/*
===================
AllocateLightmaps
===================
*/
void AllocateLightmaps( entity_t *e ) {
	int					i, j, area, actualShaders, lastLightmapArea;
	lightmapMaterial_t	*material;
	mapDrawSurface_t	*ds;
	shaderInfo_t		*si;
	lightmapBlock_t		*block;
	lightmapGroup_t		*groupList;

	qprintf( "--- AllocateLightmaps---\n" );
	numSortShaders = 0;
	for ( i = e->firstDrawSurf ; i < numMapDrawSurfs ; i++ ) {
		ds = &mapDrawSurfs[i];
		ds->lightmapNum = LIGHTMAP_NONE;
		ds->ownerGroup = NULL;
		ds->nextInGroup = NULL;
		if ( !ds->vertCount ) {
			continue;
		}
		for ( j = 0 ; j < numSortShaders ; j++ ) {
			if ( ds->mtlTex == materialGroupSortArray[j].surfaces->mtlTex ) {
				ds->nextOnShader = materialGroupSortArray[j].surfaces;
				materialGroupSortArray[j].surfaces = ds;
				materialGroupSortArray[j].numSurfaces++;
				break;
			}
		}
		if ( j == numSortShaders ) {
			if ( numSortShaders >= MAX_MAP_MATERIALS ) {
				Error( "MAX_MAP_MATERIALS (%i) exceeded", numSortShaders );
			}
			materialGroupSortArray[j].surfaces = ds;
			materialGroupSortArray[j].numSurfaces = 1;
			materialGroupSortArray[j].lightmaps = NULL;
			numSortShaders++;
		}
	}
	if ( e == entities ) {
		printf( "%5i unique shaders\n", numSortShaders );
	}

	groupList = BuildLightmapGroups( e );
	if ( !lightmapBlocks ) {
		numLightmaps = 0;
	}
	SetupLightmapGroups( groupList );

	for ( i = 0 ; i < numSortShaders ; i++ ) {
		materialGroupSortArray[i].surfaces = MergeSortLightmapSurfaces(
			materialGroupSortArray[i].surfaces, materialGroupSortArray[i].numSurfaces );
		materialGroupSortArray[i].maxArea = 0;
		for ( ds = materialGroupSortArray[i].surfaces ; ds ; ds = ds->nextOnShader ) {
			area = ds->lightmapWidth * ds->lightmapHeight;
			if ( materialGroupSortArray[i].maxArea < area ) {
				materialGroupSortArray[i].maxArea = area;
			}
		}
	}
	qsort( materialGroupSortArray, numSortShaders, sizeof( materialGroupSortArray[0] ), CompareMaterialGroupsByArea );

	actualShaders = 0;
	for ( i = 0 ; i < numSortShaders ; i++ ) {
		material = &materialGroupSortArray[i];
		si = material->surfaces->mtlTex;
		sanityCheck( allowedLmapList == NULL );
		for ( ds = material->surfaces ; ds ; ds = ds->nextOnShader ) {
			if ( !si->hasLightmap ) {
				ds->lightmapNum = LIGHTMAP_NONE;
				continue;
			}
			if ( ds->lightmapNum == LIGHTMAP_NONE ) {
				AllocateGroupLightmap( ds->ownerGroup );
			}
			AddAllowedLightmap( ds->lightmapNum );
		}
		actualShaders += FreeAllowedLightmaps();
	}
	if ( e == entities ) {
		printf( "%5i actual shaders\n", actualShaders );
	}

	lastLightmapArea = 0;
	for ( block = lightmapBlocks ; block ; block = block->next ) {
		if ( block->lightmapNum == numLightmaps - 1 ) {
			lastLightmapArea += block->width * block->height;
		}
	}
	if ( numLightmaps > 1 ) {
		lightmapEfficiency = ( c_exactLightmap + lastLightmapArea - LIGHTMAP_SIZE * LIGHTMAP_SIZE )
			* ( 100.0f / ( LIGHTMAP_SIZE * LIGHTMAP_SIZE ) ) / ( numLightmaps - 1 );
	}
	else if ( numLightmaps == 1 ) {
		lightmapEfficiency = c_exactLightmap * ( 100.0f / ( LIGHTMAP_SIZE * LIGHTMAP_SIZE ) );
	}
	qprintf( "%7i exact lightmap texels\n", c_exactLightmap );
	qprintf( "%7i block lightmap texels\n", numLightmaps * LIGHTMAP_SIZE * LIGHTMAP_SIZE );
	qprintf( "%.2f%% lightmap efficiency\n", lightmapEfficiency );
}
