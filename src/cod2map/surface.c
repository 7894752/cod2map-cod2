#include "qbsp.h"
#include "terrain_surface.h"
#include "../common/q_round.h"

extern void CheckWindingPlane( winding_t *w, vec3_t normal, vec_t dist );


mapDrawSurface_t	mapDrawSurfs[MAX_MAP_DRAW_SURFS];
int			numMapDrawSurfs;

FILE		*debugPolyFile = 0;

/*
=================
AllocDrawSurf
=================
*/
mapDrawSurface_t *AllocDrawSurf( void ) {
	mapDrawSurface_t	*ds;

	if ( numMapDrawSurfs >= MAX_MAP_DRAW_SURFS ) {
		Error( "MAX_MAP_DRAW_SURFS" );
	}
	ds = &mapDrawSurfs[ numMapDrawSurfs ];
	numMapDrawSurfs++;

	return ds;
}

/*
=============
OpenPolyFile
=============
*/
void OpenPolyFile( void ) {
	char	filename[256];

	sprintf( filename, "%s%s", source, GetPolyExtension() );
	debugPolyFile = fopen( filename, "wt" );
}

/*
=============
ClosePolyFile
=============
*/
void ClosePolyFile( void ) {
	if ( debugPolyFile ) {
		fclose( debugPolyFile );
		debugPolyFile = NULL;
	}
}

/*
=============
WriteTerrainSurfaceToPolyFile
=============
*/
void WriteTerrainSurfaceToPolyFile( terrainSurface_t *terrain ) {
	const char	*shader;
	int			vertexIndex;
	int			i;

	if ( !debugPolyFile ) {
		return;
	}

	shader = terrain->shaderInfo->shader;
	for ( i = 0 ; i < terrain->numIndexes ; i++ ) {
		if ( i % 3 == 0 ) {
			fprintf( debugPolyFile, "%s\n", shader );
			fprintf( debugPolyFile, "3\n" );
		}

		vertexIndex = terrain->indexes[i];
		fprintf( debugPolyFile, "( %g %g %g %g %g )\n",
			terrain->verts[vertexIndex].xyz[0], terrain->verts[vertexIndex].xyz[1],
			terrain->verts[vertexIndex].xyz[2], terrain->verts[vertexIndex].st[0],
			terrain->verts[vertexIndex].st[1] );
	}
}

/*
====================
ClipSideIntoTree_r

Adds non-opaque leaf fragments to the convex hull
====================
*/
void ClipSideIntoTree_r( winding_t *w, side_t *side, node_t *node ) {
	plane_t			*plane;
	winding_t		*front, *back;

	if ( !w ) {
		return;
	}

	if ( node->planenum != PLANENUM_LEAF ) {
		if ( side->planenum == node->planenum ) {
			ClipSideIntoTree_r( w, side, node->children[0] );
			return;
		}
		if ( side->planenum == ( node->planenum ^ 1) ) {
			ClipSideIntoTree_r( w, side, node->children[1] );
			return;
		}

		plane = &mapplanes[ node->planenum ];
		ClipWindingEpsilon ( w, plane->normal, plane->dist,
				0.25f, &front, &back, qtrue );
		FreeWinding( w );

		ClipSideIntoTree_r( front, side, node->children[0] );
		ClipSideIntoTree_r( back, side, node->children[1] );

		return;
	}

	// if opaque leaf, don't add
	if ( !node->opaque ) {
		AddWindingToConvexHull( w, &side->visibleHull, mapplanes[ side->planenum ].normal );
	}

	FreeWinding( w );
	return;
}

/*
=================
DrawSurfaceForSide
=================
*/
mapDrawSurface_t *DrawSurfaceForSide( bspbrush_t *b, side_t *s, winding_t *w ) {
	mapDrawSurface_t	*ds;
	int					i;
	vec2_t				mins, maxs;

	if ( w->numpoints > 64 ) {
		Error( "DrawSurfaceForSide: w->numpoints = %i", w->numpoints );
	}

	ds = AllocDrawSurf();

	ds->entitynum = b->entitynum;
	ds->brushnum = b->brushnum;
	ds->mapName = b->mapName;
	ds->mtlTex = s->shaderInfo;
	ds->lightmapInfo = s->lightmapInfo;
	ds->contents = s->contents;
	ds->toolFlags = s->toolFlags;
	ds->mapBrush = b;
	ds->side = s;
	ds->fogNum = -1;
	ds->cullgroup = b->cullgroup;
	ds->vertCount = w->numpoints;
	ds->verts = malloc( ds->vertCount * sizeof( *ds->verts ) );
	memset( ds->verts, 0, ds->vertCount * sizeof( *ds->verts ) );

	mins[0] = mins[1] = 99999;
	maxs[0] = maxs[1] = -99999;

	for ( i = 0 ; i < w->numpoints ; i++ ) {
		drawVert_t *dv = ds->verts + i;

		Vec3Copy( w->p[i], dv->xyz );
		Vec3Copy( mapplanes[s->planenum].normal, dv->normal );

		dv->st[0] = s->vecs[0][3] + Vec3Dot( s->vecs[0], dv->xyz );
		dv->st[1] = s->vecs[1][3] + Vec3Dot( s->vecs[1], dv->xyz );
		AddPointToBounds2D( dv->st, mins, maxs );

		dv->lightmap[0] = s->lightmapVecs[0][3] + Vec3Dot( s->lightmapVecs[0], dv->xyz );
		dv->lightmap[1] = s->lightmapVecs[1][3] + Vec3Dot( s->lightmapVecs[1], dv->xyz );
	}

	if ( ds->mtlTex->centerTexCoords ) {
		mins[0] = FastFloor( ( maxs[0] + mins[0] ) * 0.5f );
		mins[1] = FastFloor( ( maxs[1] + mins[1] ) * 0.5f );
		for ( i = 0 ; i < w->numpoints ; i++ ) {
			drawVert_t *dv = ds->verts + i;
			dv->st[0] -= mins[0];
			dv->st[1] -= mins[1];
		}
	}

	return ds;
}

/*
=============
WriteSideToPolyFile
=============
*/
void WriteSideToPolyFile( side_t *side, winding_t *w ) {
	shaderInfo_t	*si;
	int		i;
	float	s, t;

	if ( !debugPolyFile ) {
		return;
	}
	si = side->shaderInfo;

	fprintf( debugPolyFile, "%s\n", si->shader );
	fprintf( debugPolyFile, "%i\n", w->numpoints );
	for ( i = 0 ; i < w->numpoints ; i++ ) {
		s = Vec3Dot( w->p[i], side->vecs[0] ) + side->vecs[0][3];
		t = Vec3Dot( w->p[i], side->vecs[1] ) + side->vecs[1][3];
		fprintf( debugPolyFile, "( %g %g %g %g %g )\n", w->p[i][0], w->p[i][1], w->p[i][2], s, t );
	}
}

/*
===================
SubdivideDrawSurf
===================
*/
void SubdivideDrawSurf( mapDrawSurface_t *ds, winding_t *w, float subdivisions ) {
	int				i;
	int				axis;
	vec3_t			bounds[2];
	const float		epsilon = 0.1f;
	float			inverseSubdivisions;
	int				subFloor, subCeil;
	winding_t		*frontWinding, *backWinding;
	mapDrawSurface_t	*newds;

	if ( !w ) {
		return;
	}
	if ( w->numpoints < 3 ) {
		Error( "SubdivideDrawSurf: Bad w->numpoints" );
	}

	ClearBounds( bounds[0], bounds[1] );
	for ( i = 0 ; i < w->numpoints ; i++ ) {
		AddPointToBounds( w->p[i], bounds[0], bounds[1] );
	}

	inverseSubdivisions = 1.0f / subdivisions;
	for ( axis = 0 ; axis < 3 ; axis++ ) {
		vec3_t planePoint = { 0, 0, 0 };
		vec3_t planeNormal = { 0, 0, 0 };
		float d;

		subFloor = floor( bounds[0][axis] * inverseSubdivisions ) * subdivisions;
		subCeil = ceil( bounds[1][axis] * inverseSubdivisions ) * subdivisions;

		planePoint[axis] = subFloor + subdivisions;
		planeNormal[axis] = -1;

		d = Vec3Dot( planePoint, planeNormal );

		// subdivide if necessary
		if ( subCeil - subFloor > subdivisions ) {
			// gets the next subdivision
			ClipWindingEpsilon( w, planeNormal, d, epsilon, &frontWinding, &backWinding, qfalse );
			if ( !frontWinding ) {
				w = backWinding;
			} else if ( !backWinding ) {
				w = frontWinding;
			} else {
				SubdivideDrawSurf( ds, frontWinding, subdivisions );
				SubdivideDrawSurf( ds, backWinding, subdivisions );

				return;
			}
		}
	}

	// emit this surface
	CheckWindingPlane( w, mapplanes[ds->side->planenum].normal, mapplanes[ds->side->planenum].dist );
	newds = DrawSurfaceForSide( ds->mapBrush, ds->side, w );
	newds->fogNum = ds->fogNum;
}

/*
================
WindingFromDrawSurf
================
*/
winding_t *WindingFromDrawSurf( mapDrawSurface_t *ds ) {
	winding_t	*w;
	int			i;

	w = AllocWinding( ds->vertCount );
	w->numpoints = ds->vertCount;
	for ( i = 0 ; i < ds->vertCount ; i++ ) {
		Vec3Copy( ds->verts[i].xyz, w->p[i] );
	}
	return w;
}

/*
=====================
SubdivideDrawSurfs

Chop up surfaces that have subdivision attributes
=====================
*/
void SubdivideDrawSurfs( entity_t *e, tree_t *tree ) {
	int					i;
	mapDrawSurface_t	*ds;
	int					numBaseDrawSurfs;
	winding_t			*w;
	float				subdivision;
	shaderInfo_t		*si;

	qprintf( "----- SubdivideDrawSurfs -----\n");
	numBaseDrawSurfs = numMapDrawSurfs;
	for ( i = e->firstDrawSurf ; i < numBaseDrawSurfs ; i++ ) {
		ds = &mapDrawSurfs[i];

		// only subdivide brush sides, not patches or misc_models
		if ( !ds->side ) {
			continue;
		}

		// check subdivision for shader
		si = ds->side->shaderInfo;
		if ( !si ) {
			continue;
		}

		if (ds->mtlTex->autosprite || si->autosprite) {
			continue;
		}

		subdivision = si->subdivisions;
		if ( !subdivision ) {
			continue;
		}

		w = WindingFromDrawSurf( ds );
		ds->vertCount = 0;
		SubdivideDrawSurf( ds, w, subdivision );
	}
}

/*
=====================
ClipSidesIntoTree

Creates side->visibleHull for all visible sides

The drawsurf for a side will consist of the convex hull of
all points in non-opaque clusters, which allows overlaps
to be trimmed off automatically.
=====================
*/
void ClipSidesIntoTree( entity_t *e, tree_t *tree ) {
	bspbrush_t		*b;
	int				i;
	winding_t		*w;
	side_t			*side;
	shaderInfo_t	*si;

	qprintf( "----- ClipSidesIntoTree -----\n");

	for ( b = e->brushes ; b ; b = b->next ) {
		for ( i = 0 ; i < b->sideCount ; i++ ) {
			side = &b->sides[i];
			if ( !side->winding) {
				continue;
			}
			w = CopyWinding( side->winding );
			side->visibleHull = NULL;
			ClipSideIntoTree_r( w, side, tree->headnode );

			w = side->visibleHull;
			if ( !w ) {
				continue;
			}
			si = side->shaderInfo;
			if ( !si ) {
				continue;
			}
			// always use the original quad winding for auto sprites
			if ( side->shaderInfo->autosprite ) {
				w = side->winding;
			}
			// non-drawn sides that still cast shadows go to the debug poly file
			if ( ( si->surfaceFlags & SURF_NODRAW ) && !( si->surfaceFlags & SURF_NOCASTSHADOW ) ) {
				WriteSideToPolyFile( side, w );
			}

			if ( side->bevel ) {
				Error( "monkey tried to create draw surface for brush bevel" );
			}

			CheckWindingPlane( w, mapplanes[side->planenum].normal, mapplanes[side->planenum].dist );
			DrawSurfaceForSide( b, side, w );
		}
	}
}
