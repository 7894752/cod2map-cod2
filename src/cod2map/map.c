#include "qbsp.h"
#include "../common/q_shared.h"
#include "../common/texturevecs.h"
#include "../common/cmdlib_path.h"
#include "../src/universal/q_parse.h"
#include "../src/universal/assertive.h"

#define PLANE_HASHES	1024
#define	NORMAL_EPSILON	0.0000001
#define	DIST_EPSILON	0.001


plane_t		*planehash[PLANE_HASHES];
plane_t		mapplanes[MAX_MAP_PLANES];
int			nummapplanes;

vec3_t baseaxis[18] =
{
	{0,0,1}, {1,0,0}, {0,-1,0},
	{0,0,-1}, {1,0,0}, {0,-1,0},
	{1,0,0}, {0,1,0}, {0,0,-1},
	{-1,0,0}, {0,1,0}, {0,0,-1},
	{0,1,0}, {1,0,0}, {0,0,-1},
	{0,-1,0}, {1,0,0}, {0,0,-1}
};

vec3_t		map_mins, map_maxs;

int			numMapPatches;
int			c_boxbevels;
int			c_edgebevels;
int			c_areaportals;
int			c_detail;
int			c_structural;

bspbrush_t	*buildBrush;

int			entitySourceBrushes;
int			currentEntNum;
entity_t	*mapent;

#define CONTENTS_CLIP_MASK	( CONTENTS_MISSILECLIP | CONTENTS_VEHICLECLIP | CONTENTS_AI_NOSIGHT | CONTENTS_CLIPSHOT | CONTENTS_PLAYERCLIP | CONTENTS_MONSTERCLIP )

enum {
	TEST_EXPAND_NONE,
	TEST_EXPAND_PLAYER,
	TEST_EXPAND_POINT
};

extern int	testExpand;

int		BrushOnPlaneSide( bspbrush_t *brush, const vec3_t normal, float dist, float epsilon );
bspbrush_t	*CopyBrushCollisionSides( bspbrush_t *brush );
void	ParseMapFile( const char *filename, const char *mapName, char *buffer, const orientation_t *orient, float scale, int prefabIndex );

/*
================
PlaneEqual
================
*/
qboolean PlaneEqual( plane_t *p, vec3_t normal, vec_t dist )
{
	if ( fabs(p->normal[0] - normal[0]) < NORMAL_EPSILON
		&& fabs(p->normal[1] - normal[1]) < NORMAL_EPSILON
		&& fabs(p->normal[2] - normal[2]) < NORMAL_EPSILON
		&& fabs(p->dist - dist) < DIST_EPSILON )
		return qtrue;
	return qfalse;
}

/*
================
AddPlaneToHash
================
*/
void	AddPlaneToHash (plane_t *p)
{
	int		hash;

	hash = (int)fabs(p->dist) / 8;
	hash &= (PLANE_HASHES-1);

	p->hash_chain = planehash[hash];
	planehash[hash] = p;
}

/*
================
CreateNewFloatPlane
================
*/
int CreateNewFloatPlane (vec3_t normal, vec_t dist)
{
	plane_t	*p, temp;
	int		type;

	if (Vec3Length(normal) < 0.5)
	{
		_printf( "FloatPlane: bad normal\n");
		return -1;
	}

	// create a new plane
	if (nummapplanes+2 > MAX_MAP_PLANES)
		Error ("MAX_MAP_PLANES");

	p = &mapplanes[nummapplanes];
	Vec3Copy (normal, p->normal);
	p->dist = dist;

	// Classify axial normals before storing the plane pair.
	if (p->normal[0] == 1.0 || p->normal[0] == -1.0)
		type = PLANE_X;
	else if (p->normal[1] == 1.0 || p->normal[1] == -1.0)
		type = PLANE_Y;
	else if (p->normal[2] == 1.0 || p->normal[2] == -1.0)
		type = PLANE_Z;
	else
		type = PLANE_NON_AXIAL;
	p->type = (p+1)->type = type;

	Vec3Sub (vec3_origin, normal, (p+1)->normal);
	(p+1)->dist = -dist;

	nummapplanes += 2;

	// Always put axial planes facing positive first.
	if (p->type < PLANE_NON_AXIAL)
	{
		if (p->normal[0] < 0 || p->normal[1] < 0 || p->normal[2] < 0)
		{
			// flip order
			temp = *p;
			*p = *(p+1);
			*(p+1) = temp;

			AddPlaneToHash (p);
			AddPlaneToHash (p+1);
			return nummapplanes - 1;
		}
	}

	AddPlaneToHash (p);
	AddPlaneToHash (p+1);
	return nummapplanes - 2;
}

/*
==============
SnapVector
==============
*/
static qboolean SnapVector( vec3_t normal ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ )
	{
		if ( fabs(normal[i] - 1.0f) < NORMAL_EPSILON )
		{
			Vec3Clear (normal);
			normal[i] = 1;
			return qtrue;
		}
		if ( fabs(normal[i] - -1.0f) < NORMAL_EPSILON )
		{
			Vec3Clear (normal);
			normal[i] = -1;
			return qtrue;
		}
	}
	return qfalse;
}

/*
==============
SnapPlane
==============
*/
void	SnapPlane( vec3_t normal, vec_t *dist ) {
	SnapVector( normal );

	if ( fabs( *dist - Q_rint( *dist ) ) < DIST_EPSILON ) {
		*dist = Q_rint( *dist );
	}
}

/*
=============
FindFloatPlane

=============
*/
int		FindFloatPlane( vec3_t normal, vec_t dist ) {
	int		i;
	plane_t	*p;
	int		hash, h;

	SnapPlane( normal, &dist );
	hash = (int)fabs(dist) / 8;
	hash &= (PLANE_HASHES-1);

	// search the border bins as well
	for ( i = -1 ; i <= 1 ; i++ ) {
		h = (hash+i)&(PLANE_HASHES-1);
		for ( p = planehash[h] ; p ; p = p->hash_chain ) {
			if ( PlaneEqual( p, normal, dist ) ) {
				return p - mapplanes;
			}
		}
	}

	return CreateNewFloatPlane( normal, dist );
}

/*
================
MapPlaneFromPoints
================
*/
int MapPlaneFromPoints( vec3_t p0, vec3_t p1, vec3_t p2 ) {
	vec3_t	t1, t2, normal;
	vec_t	dist;

	Vec3Sub( p0, p1, t1 );
	Vec3Sub( p2, p1, t2 );
	Vec3Cross( t1, t2, normal );
	Vec3Normalize( normal );

	dist = Vec3Dot( p0, normal );

	return FindFloatPlane( normal, dist );
}

/*
===========
SetBrushContents

The contents on all sides of a brush should be the same
Sets contentsShader, contents, opaque, and detail
===========
*/
void SetBrushContents( bspbrush_t *b ) {
	int			contents, c2;
	int			allContents;
	side_t		*s;
	int			i;
	qboolean	mixed;
	int			allFlags;

	s = &b->sides[0];
	contents = s->contents;
	b->contentShader = s->shaderInfo;
	mixed = qfalse;

	allContents = s->contents;
	allFlags = s->surfaceFlags;
	b->isOccluder = qfalse;

	for ( i = 1 ; i < b->sideCount ; i++ ) {
		s = &b->sides[i];

		if ( !s->shaderInfo ) {
			continue;
		}

		c2 = s->contents;
		if ( c2 != contents ) {
			mixed = qtrue;
		}

		allFlags |= s->surfaceFlags;
		allContents |= s->contents;
		b->isOccluder |= s->shaderInfo->isOccluder;
	}

	if ( mixed ) {
		qprintf( "Map %s, Entity %i, Brush %i: mixed face contents\n", b->mapName, b->entitynum, b->brushnum );
	}

	if ( ( contents & CONTENTS_DETAIL ) && ( contents & CONTENTS_STRUCTURAL ) ) {
		_printf( "Entity %i, Brush %i: mixed CONTENTS_DETAIL and CONTENTS_STRUCTURAL\n", num_entities - 1, entitySourceBrushes );
		contents &= ~CONTENTS_DETAIL;
	}

	// the fulldetail flag will cause detail brushes to be
	// treated like normal brushes
	if ( fulldetail ) {
		contents &= ~CONTENTS_DETAIL;
	}

	// all translucent brushes that aren't specirically made structural will
	// be detail
	if ( ( contents & CONTENTS_TRANSLUCENT ) && !( contents & CONTENTS_STRUCTURAL ) ) {
		contents |= CONTENTS_DETAIL;
	}

	if ( allContents & CONTENTS_ORIGIN ) {
		contents |= CONTENTS_ORIGIN;
	}

	if ( contents & CONTENTS_DETAIL ) {
		c_detail++;
		b->detail = qtrue;
	} else {
		c_structural++;
		b->detail = qfalse;
	}

	b->portal = ( allFlags & SURF_PORTAL ) != 0;

	if ( contents & CONTENTS_TRANSLUCENT ) {
		b->opaque = qfalse;
	} else {
		b->opaque = qtrue;
	}

	b->noBspOutput = qfalse;
	if ( contents & CONTENTS_NONCOLLIDING ) {
		b->noBspOutput = qtrue;
	} else if ( !b->opaque ) {
		if ( ( allFlags & ~( SURF_NODAMAGE | SURF_NOIMPACT | SURF_NOMARKS | SURF_NOLIGHTMAP | SURF_POINTLIGHT | SURF_NOSTEPS ) ) == ( SURF_PORTAL | SURF_NONSOLID | SURF_NODRAW ) ) {
			b->noBspOutput = qtrue;
		} else if ( b->isOccluder ) {
			b->noBspOutput = qtrue;
		}
	}

	b->contents = contents;
}

/*
=================
BevelShaderForNormal

The bevel gets the material of the side that faces most like it
=================
*/
static shaderInfo_t *BevelShaderForNormal( const vec3_t normal ) {
	int				i;
	float			dot, bestDot;
	shaderInfo_t	*bestShader;

	bestDot = 0;
	bestShader = NULL;
	for ( i = 0 ; i < buildBrush->sideCount ; i++ ) {
		if ( !buildBrush->sides[i].shaderInfo ) {
			continue;
		}
		dot = Vec3Dot( mapplanes[buildBrush->sides[i].planenum].normal, normal );
		if ( bestDot < dot ) {
			bestShader = buildBrush->sides[i].shaderInfo;
			bestDot = dot;
		}
	}
	return bestShader;
}

/*
=================
AddEdgeBevels
=================
*/
static void AddEdgeBevels( void ) {
	int			i, edgeIndex[2];
	int			dir;
	float		dist;
	winding_t	*w;
	side_t		*s2;
	vec3_t		vec, normal;

	// test the non-axial plane edges
	for ( i = 6 ; i < buildBrush->sideCount ; i++ ) {
		w = buildBrush->sides[i].winding;
		if ( !w ) {
			continue;
		}
		for ( edgeIndex[0] = w->numpoints - 1, edgeIndex[1] = 0;
			edgeIndex[1] < w->numpoints; edgeIndex[0] = edgeIndex[1]++ ) {
			Vec3Sub( w->p[edgeIndex[1]], w->p[edgeIndex[0]], vec );
			if ( Vec3Normalize( vec ) < 0.5f ) {
				continue;
			}
			if ( SnapVector( vec ) ) {
				continue;	// axial
			}
			if ( vec[2] > 0.866f || vec[2] < -0.866f ) {
				continue;
			}

			// try the two possible slanted planes through this edge
			Vec3CrossWithUp( vec, normal );
			Vec3Normalize( normal );
			for ( dir = 0 ; dir < 2 ; dir++ ) {
				Vec3Negate( normal, normal );
				dist = Vec3Dot( normal, w->p[edgeIndex[0]] );
				SnapPlane( normal, &dist );

				// if all the points on all the sides are
				// behind this plane, it is a proper edge bevel
				if ( BrushOnPlaneSide( buildBrush, normal, dist, 0.5f ) != SIDE_BACK ) {
					continue;
				}

				// add this plane
				if ( buildBrush->sideCount == MAX_BUILD_SIDES ) {
					Error( "MAX_BUILD_SIDES" );
				}
				s2 = &buildBrush->sides[buildBrush->sideCount];
				buildBrush->sideCount++;
				memset( s2, 0, sizeof( *s2 ) );
				s2->planenum = FindFloatPlane( normal, dist );
				s2->contents = buildBrush->sides[0].contents;
				s2->bevel = qtrue;
				s2->shaderInfo = BevelShaderForNormal( normal );
				c_edgebevels++;
			}
		}
	}
}

/*
=================
RemoveSidesWithoutWindings
=================
*/
void RemoveSidesWithoutWindings( void ) {
	int		i, j;

	j = 0;
	for ( i = 0 ; i < buildBrush->sideCount ; i++ ) {
		if ( !buildBrush->sides[i].winding ) {
			continue;
		}
		if ( j != i ) {
			buildBrush->sides[j] = buildBrush->sides[i];
		}
		j++;
	}
	buildBrush->sideCount = j;
}

/*
=================
AddBrushBevels

Adds any additional planes necessary to allow the brush being
built to be expanded against axial bounding boxes
=================
*/
static void AddBrushBevels( void ) {
	side_t	*s;
	int		i, order;
	side_t	sidetemp;
	int		dir, axis;
	vec3_t	normal;
	float	dist;

	//
	// add the axial planes
	//
	order = 0;
	for ( axis = 0 ; axis < 3 ; axis++ ) {
		for ( dir = -1 ; dir <= 1 ; dir += 2, order++ ) {
			// see if the plane is allready present
			for ( i = 0, s = buildBrush->sides ; i < buildBrush->sideCount ; i++, s++ ) {
				if ( mapplanes[s->planenum].normal[axis] == dir ) {
					break;
				}
			}

			if ( i == buildBrush->sideCount ) {
				// add a new side
				if ( buildBrush->sideCount == MAX_BUILD_SIDES ) {
					Error( "MAX_BUILD_SIDES" );
				}
				memset( s, 0, sizeof( *s ) );
				Vec3Clear( normal );
				normal[axis] = dir;
				if ( dir == 1 ) {
					dist = buildBrush->maxs[axis];
				} else {
					dist = -buildBrush->mins[axis];
				}
				buildBrush->sideCount++;
				s->planenum = FindFloatPlane( normal, dist );
				s->contents = buildBrush->sides[0].contents;
				s->bevel = qtrue;
				s->shaderInfo = BevelShaderForNormal( normal );
				c_boxbevels++;
			}

			// if the plane is not in it canonical order, swap it
			if ( i != order ) {
				sidetemp = buildBrush->sides[order];
				buildBrush->sides[order] = buildBrush->sides[i];
				buildBrush->sides[i] = sidetemp;
			}
		}
	}

	//
	// add the edge bevels
	//
	AddEdgeBevels();
}

/*
===============
FinishBrush

Produces a final brush based on the buildBrush->sides array
and links it to the current entity
===============
*/
static bspbrush_t *FinishBrush( const char *mapName ) {
	bspbrush_t	*b;
	int			i;

	// create windings for sides and bounds for brush
	if ( !CreateBrushWindings( buildBrush ) ) {
		// don't keep this brush
		return NULL;
	}

	// brushes that will not be visible at all are forced to be detail
	if ( buildBrush->contents & CONTENTS_CLIP_MASK )
	{
		buildBrush->detail = qtrue;
		c_detail++;
	}

	//
	// origin brushes are removed, but they set
	// the rotation origin for the rest of the brushes
	// in the entity.  After the entire entity is parsed,
	// the planenums and texinfos will be adjusted for
	// the origin brush
	//
	if ( buildBrush->contentShader->toolFlags & TOOL_ORIGIN )
	{
		char	string[32];
		vec3_t	origin;

		if (num_entities == 1) {
			_printf ("Entity %i, Brush %i: origin brushes not allowed in world\n"
				,  num_entities - 1, entitySourceBrushes);
			return NULL;
		}

		Vec3Add (buildBrush->mins, buildBrush->maxs, origin);
		Vec3Scale (origin, 0.5f, origin);

		sprintf (string, "%i %i %i", (int)origin[0], (int)origin[1], (int)origin[2]);
		SetKeyValue (&entities[num_entities - 1], "origin", string);

		Vec3Copy (origin, entities[num_entities - 1].origin);

		// don't keep this brush
		return NULL;
	}

	RemoveSidesWithoutWindings();
	AddBrushBevels();

	// keep it
	b = CopyBrush( buildBrush );

	for ( i = 0 ; i < buildBrush->sideCount ; i++ ) {
		if ( buildBrush->sides[i].winding ) {
			FreeWinding( buildBrush->sides[i].winding );
			buildBrush->sides[i].winding = NULL;
		}
	}

	b->entitynum = currentEntNum-1;
	b->brushnum = entitySourceBrushes;
	b->mapName = mapName;

	b->original = b;

	b->next = mapent->brushes;
	mapent->brushes = b;

	return b;
}

/*
=================
ParseSideMaterial
=================
*/
static shaderInfo_t *ParseSideMaterial( const char **data_p, const char *mapName, const vec4_t plane,
	const orientation_t *orient, float orientScale, float texScale, float vecs[2][4] ) {
	const char		*token;
	shaderInfo_t	*si;
	float			scale[2];
	float			shift[2];
	float			rotate;
	float			skew;
	float			mappingVecs[2][4];

	Com_SetSpaceDelimited( qtrue );
	token = Com_ParseOnLine( data_p );
	Com_SetSpaceDelimited( qfalse );
	si = ShaderInfoForShader( token );

	scale[0] = Com_ParseFloatOnLine( data_p );
	scale[1] = Com_ParseFloatOnLine( data_p );
	shift[0] = Com_ParseFloatOnLine( data_p );
	shift[1] = Com_ParseFloatOnLine( data_p );
	rotate = Com_ParseFloatOnLine( data_p );
	skew = Com_ParseFloatOnLine( data_p );

	if ( scale[0] == 0 || scale[1] == 0 ) {
		Error( "Map %s, Entity %i, Brush %i:  Material with 0 texture scale.\nOpen and re-save '%s' from Radiant to fix this.",
			mapName, currentEntNum - 1, entitySourceBrushes, mapName );
	}

	QuakeTextureVecs( plane, scale, shift, rotate, skew, mappingVecs );

	mappingVecs[0][3] = -mappingVecs[0][3];
	ScaledOrientationPlaneToWorldPlane( orient, orientScale, mappingVecs[0], vecs[0] );
	Vec4Scale( vecs[0], texScale / orientScale, vecs[0] );
	vecs[0][3] = -vecs[0][3];

	mappingVecs[1][3] = -mappingVecs[1][3];
	ScaledOrientationPlaneToWorldPlane( orient, orientScale, mappingVecs[1], vecs[1] );
	vecs[1][3] = -vecs[1][3];
	Vec4Scale( vecs[1], texScale / orientScale, vecs[1] );

	return si;
}

/*
=================
ParseRawBrush

Just parses the sides into buildBrush->sides[], nothing else.
no validation, back plane removal, etc.
=================
*/
#line 785
void ParseRawBrush( const char **data_p, const orientation_t *orient, float brushScale, const char *mapName ) {
	side_t		*side;
	vec3_t		planepts[3];
	vec4_t		plane;
	vec4_t		worldPlane;
	shaderInfo_t	*si;
	int			contents;
	int			toolFlags;
	const char	*token;

	assert( brushScale * brushScale > EQUAL_EPSILON * EQUAL_EPSILON );

	buildBrush->sideCount = 0;
	buildBrush->detail = qfalse;

	contents = ParseContentsFlags( data_p );
	toolFlags = ParseToolFlags( data_p );

	for ( token = Com_Parse( data_p ); token[0]; token = Com_Parse( data_p ) ) {
		if ( !strcmp( token, "}" ) ) {
			break;
		}
		Com_UngetToken();

		if ( buildBrush->sideCount == MAX_BUILD_SIDES ) {
			Error( "MAX_BUILD_SIDES (%i) -- brush too complex", MAX_BUILD_SIDES );
		}

		side = &buildBrush->sides[ buildBrush->sideCount ];
		memset( side, 0, sizeof( *side ) );
		buildBrush->sideCount++;

		// read the three point plane definition
		Com_Parse1DMatrix( data_p, 3, planepts[0] );
		Com_Parse1DMatrix( data_p, 3, planepts[1] );
		Com_Parse1DMatrix( data_p, 3, planepts[2] );

		PlaneFromPoints( plane, planepts[0], planepts[1], planepts[2] );
		ScaledOrientationPlaneToWorldPlane( orient, brushScale, plane, worldPlane );
		side->planenum = FindFloatPlane( worldPlane, worldPlane[3] );

		side->shaderInfo = ParseSideMaterial( data_p, mapName, plane, orient, brushScale, 1.0f, side->vecs );
		side->lightmapInfo = ParseSideMaterial( data_p, mapName, plane, orient, brushScale, sampleScale, side->lightmapVecs );

		si = side->shaderInfo;
		side->contents = si->contents;
		if ( contents & CONTENTS_DETAIL ) {
			side->contents |= CONTENTS_DETAIL;
		}
		if ( contents & CONTENTS_NONCOLLIDING ) {
			side->contents |= CONTENTS_NONCOLLIDING;
		}
		if ( contents & ( CONTENTS_CLIPSHOT | CONTENTS_MISSILECLIP ) ) {
			side->contents &= ~( CONTENTS_DETAIL | CONTENTS_SOLID );
		}
		if ( contents & CONTENTS_CLIPSHOT ) {
			side->contents |= CONTENTS_CLIPSHOT;
		}
		if ( contents & CONTENTS_MISSILECLIP ) {
			side->contents |= CONTENTS_MISSILECLIP;
		}
		side->surfaceFlags = si->surfaceFlags;
		side->toolFlags = toolFlags | si->toolFlags;
	}
}

/*
=================
RemoveDuplicateBrushPlanes

Returns false if the brush has a mirrored set of planes,
meaning it encloses no volume.
Also removes planes without any normal
=================
*/
qboolean RemoveDuplicateBrushPlanes( bspbrush_t * b ) {
	int			i, j, k;
	side_t		*sides;

	sides = b->sides;

	for ( i = 1 ; i < b->sideCount ; i++ ) {

		// check for a degenerate plane
		if ( sides[i].planenum == -1) {
			_printf ("Map %s, Entity %i, Brush %i: degenerate plane\n"
				, b->mapName, b->entitynum, b->brushnum);
			// remove it
			for ( k = i + 1 ; k < b->sideCount ; k++ ) {
				sides[k-1] = sides[k];
			}
			b->sideCount--;
			i--;
			continue;
		}

		// check for duplication and mirroring
		for ( j = 0 ; j < i ; j++ ) {
			if ( sides[i].planenum == sides[j].planenum ) {
				_printf ("Map %s, Entity %i, Brush %i: duplicate plane\n"
					, b->mapName, b->entitynum, b->brushnum);
				// remove the second duplicate
				for ( k = i + 1 ; k < b->sideCount ; k++ ) {
					sides[k-1] = sides[k];
				}
				b->sideCount--;
				i--;
				break;
			}

			if ( sides[i].planenum == (sides[j].planenum ^ 1) ) {
				// mirror plane, brush is invalid
				_printf ("Map %s, Entity %i, Brush %i: mirrored plane\n"
					, b->mapName, b->entitynum, b->brushnum);
				return qfalse;
			}
		}
	}
	return qtrue;
}

/*
=================
ParseBrush
=================
*/
static void ParseBrush( const char **data_p, const orientation_t *orient, float scale, const char *mapName ) {
	ParseRawBrush( data_p, orient, scale, mapName );

	buildBrush->portalareas[0] = -1;
	buildBrush->portalareas[1] = -1;
	buildBrush->entitynum = currentEntNum - 1;
	buildBrush->brushnum = entitySourceBrushes;
	buildBrush->mapName = mapName;

	if ( !RemoveDuplicateBrushPlanes( buildBrush ) ) {
		return;
	}

	SetBrushContents( buildBrush );

	// allow detail brushes to be removed
	if ( nodetail && ( buildBrush->contents & CONTENTS_DETAIL ) ) {
		FreeBrush( buildBrush );
		return;
	}

	// allow water brushes to be removed
	if ( nowater && ( buildBrush->contents & CONTENTS_WATER ) ) {
		FreeBrush( buildBrush );
		return;
	}

	FinishBrush( mapName );
}

/*
================
MoveBrushesToWorld

Takes all of the brushes from the current entity and
adds them to the world's brush list.

Used by func_group
================
*/
void MoveBrushesToWorld( entity_t *ent, int cullGroup ) {
	bspbrush_t	*b, *next;
	parseMesh_t	*pm;

	for ( b = ent->brushes ; b ; b = next ) {
		next = b->next;
		b->cullgroup = cullGroup;
		b->next = entities[0].brushes;
		entities[0].brushes = b;
	}
	ent->brushes = NULL;

	if ( ent->patches ) {
		for ( pm = ent->patches ; pm->next ; pm = pm->next ) {
			pm->cullgroup = cullGroup;
		}
		pm->cullgroup = cullGroup;
		pm->next = entities[0].patches;
		entities[0].patches = ent->patches;
		ent->patches = NULL;
	}
}

/*
================
AdjustBrushesForOrigin
================
*/
#line 998
void AdjustBrushesForOrigin( entity_t *ent ) {
	bspbrush_t	*b;
	int			i;
	side_t		*s;
	vec_t		newdist;
	parseMesh_t	*p;

	assert( ent );
	assert( ent->brushes || ent->patches );

	for ( b = ent->brushes ; b ; b = b->next ) {
		for ( i = 0 ; i < b->sideCount ; i++ ) {
			s = &b->sides[i];
			newdist = mapplanes[s->planenum].dist - Vec3Dot( mapplanes[s->planenum].normal, ent->origin );
			s->planenum = FindFloatPlane( mapplanes[s->planenum].normal, newdist );
			if ( s->winding ) {
				FreeWinding( s->winding );
				s->winding = NULL;
			}
			s->vecs[0][3] += Vec3Dot( s->vecs[0], ent->origin );
			s->vecs[1][3] += Vec3Dot( s->vecs[1], ent->origin );
			s->lightmapVecs[0][3] += Vec3Dot( s->lightmapVecs[0], ent->origin );
			s->lightmapVecs[1][3] += Vec3Dot( s->lightmapVecs[1], ent->origin );
		}
		CreateBrushWindings( b );
	}

	for ( p = ent->patches ; p ; p = p->next ) {
		for ( i = 0 ; i < p->mesh.width * p->mesh.height ; i++ ) {
			Vec3Sub( p->mesh.verts[i].xyz, ent->origin, p->mesh.verts[i].xyz );
		}
	}
}

void ParsePatch( const char **data_p, qboolean isTerrain, const orientation_t *orient, float scale, const char *mapName );

/*
================
LoadPrefab
================
*/
#line 1065
static void LoadPrefab( const char *prefabName, const orientation_t *or, float scale, int prefabIndex ) {
	char	filename[1024];
	void	*buffer;

	assert( prefabName );
	assert( or );

	strcpy( filename, ExpandPath( va( "map_source\\%s", prefabName ) ) );
	if ( LoadFile( filename, &buffer ) < 0 ) {
		printf( "Prefab '%s' not found\n", prefabName );
		return;
	}
	ParseMapFile( filename, strdup( prefabName ), buffer, or, scale, prefabIndex );
	free( buffer );
}

/*
================
ParseMapEntity
================
*/
static qboolean ParseMapEntity( const char **data_p, const orientation_t *orient, float scale, const char *mapName, int prefabIndex ) {
	epair_t			*e;
	const char		*token;
	const char		*classname;
	const char		*value;
	orientation_t	local;
	orientation_t	world;
	vec3_t			angles;

	token = Com_Parse( data_p );
	if ( !token[0] ) {
		return qfalse;
	}

	if ( strcmp( token, "{" ) ) {
		Error( "ParseEntity: { not found, found %s on line %d - last entity was at: <%4.2f, %4.2f, %4.2f>...",
			token, Com_GetCurrentParseLine(), entities[num_entities].origin[0], entities[num_entities].origin[1], entities[num_entities].origin[2] );
	}

	if ( num_entities == MAX_MAP_ENTITIES ) {
		Error( "num_entities == MAX_MAP_ENTITIES" );
	}

	entitySourceBrushes = 0;
	mapent = &entities[num_entities];
	currentEntNum++;
	num_entities++;
	memset( mapent, 0, sizeof( *mapent ) );

	do {
		token = Com_Parse( data_p );
		if ( !token[0] ) {
			Error( "ParseEntity: EOF without closing brace" );
		}
		if ( !strcmp( token, "}" ) ) {
			break;
		}

		if ( !strcmp( token, "{" ) ) {
			token = Com_Parse( data_p );
			if ( !token[0] ) {
				break;
			}

			if ( !strcmp( token, "curve" ) ) {
				numMapPatches++;
				ParsePatch( data_p, qfalse, orient, scale, mapName );
			} else if ( !strcmp( token, "mesh" ) ) {
				numMapPatches++;
				ParsePatch( data_p, qtrue, orient, scale, mapName );
			} else {
				Com_UngetToken();
				ParseBrush( data_p, orient, scale, mapName );
			}
			entitySourceBrushes++;
		} else {
			e = ParseEpair( (char *)token, (char **)data_p );
			e->next = mapent->epairs;
			mapent->epairs = e;
		}
	} while ( 1 );

	if ( mapent->origin[0] || mapent->origin[1] || mapent->origin[2] ) {
		if ( !mapent->brushes && !mapent->patches ) {
			Error( "Map %s, Entity %i, Brush 0, Origin %f %f %f: Model is an origin brush only",
				mapName, currentEntNum - 1, mapent->origin[0], mapent->origin[1], mapent->origin[2] );
		} else
			AdjustBrushesForOrigin( mapent );
	}

	if ( mapent->brushes || mapent->patches || mapent->terrainSurfaces ) {
		world = *orient;
	} else {
		GetVectorForKey( mapent, "origin", local.origin );
		GetVectorForKey( mapent, "angles", angles );
		AnglesToAxis( angles, local.axis );
		OrientationConcatenate( &local, orient, &world );
		AxisToAngles( world.axis, angles );
		Vec3Copy( world.origin, mapent->origin );
		SetKeyValue( mapent, "origin", va( "%g %g %g", mapent->origin[0], mapent->origin[1], mapent->origin[2] ) );
		if ( !Vec3Compare( angles, vec3_origin ) || ValueForKey( mapent, "angles" )[0] ) {
			SetKeyValue( mapent, "angles", va( "%g %g %g", angles[0], angles[1], angles[2] ) );
		}
	}

	classname = ValueForKey( mapent, "classname" );
	if ( !strcmp( classname, "group_info" ) ) {
		num_entities--;
		return qtrue;
	}

	if ( !strcmp( classname, "func_group" ) || ( !strcmp( classname, "worldspawn" ) && num_entities > 1 ) ) {
		MoveBrushesToWorld( mapent, -1 );
		num_entities--;
		return qtrue;
	}

	if ( !strcmp( classname, "func_cullgroup" ) ) {
		if ( numCullGroups >= MAX_MAP_CULLGROUPS ) {
			Error( "MAX_MAP_CULLGROUPS (%i) exceeded\n", MAX_MAP_CULLGROUPS );
		}
		MoveBrushesToWorld( mapent, numCullGroups );
		num_entities--;
		numCullGroups++;
		return qtrue;
	}

	if ( !strcmp( classname, "misc_prefab" ) ) {
		value = ValueForKey( mapent, "model" );
		if ( !value[0] ) {
			Error( "misc_prefab at (%g %g %g) has no model", mapent->origin[0], mapent->origin[1], mapent->origin[2] );
		}
		num_entities--;
		LoadPrefab( value, &world, scale, num_entities );
	}

	if ( prefabIndex != -1 ) {
		value = ValueForKey( mapent, "targetname" );
		if ( !strncmp( value, "auto", 4 ) ) {
			SetKeyValue( mapent, "targetname", va( "pf%i_%s", prefabIndex, value ) );
		}
		value = ValueForKey( mapent, "target" );
		if ( !strncmp( value, "auto", 4 ) ) {
			SetKeyValue( mapent, "target", va( "pf%i_%s", prefabIndex, value ) );
		}
		value = ValueForKey( mapent, "target" );
		if ( !strncmp( value, "auto", 4 ) ) {
			SetKeyValue( mapent, "target", va( "pf%i_%s", prefabIndex, value ) );
		}
		value = ValueForKey( mapent, "script_exploder" );
		if ( value[0] ) {
			SetKeyValue( mapent, "script_exploder", va( "%i%s", prefabIndex, value ) );
		}
	}

	return qtrue;
}

/*
=============
ParseCollMapEntity
=============
*/
static qboolean ParseCollMapEntity( const char *mapName, const char **data_p, const vec3_t origin, const vec3_t angles, float scale ) {
	epair_t			*e;
	const char		*token;
	orientation_t	orient;

	token = Com_Parse( data_p );
	if ( !token[0] ) {
		return qfalse;
	}

	if ( strcmp( token, "{" ) ) {
		Error( "ParseCollMapEntity: { not found, found %s on line %d", token, Com_GetCurrentParseLine() );
	}

	if ( num_entities == MAX_MAP_ENTITIES ) {
		Error( "num_entities == MAX_MAP_ENTITIES" );
	}

	entitySourceBrushes = 0;
	mapent = &entities[num_entities];
	memset( mapent, 0, sizeof( *mapent ) );

	AnglesToAxis( angles, orient.axis );
	Vec3Copy( origin, orient.origin );

	do {
		token = Com_Parse( data_p );
		if ( !token[0] ) {
			Error( "ParseEntity: EOF without closing brace" );
		}
		if ( !strcmp( token, "}" ) ) {
			break;
		}

		if ( !strcmp( token, "{" ) ) {
			token = Com_Parse( data_p );
			if ( !token[0] ) {
				break;
			}

			if ( !strcmp( token, "curve" ) ) {
				numMapPatches++;
				Error( "cannot have curves in collision maps" );
			} else if ( !strcmp( token, "mesh" ) ) {
				numMapPatches++;
				Error( "cannot have patch terrain in collision maps" );
			} else {
				Com_UngetToken();
				ParseBrush( data_p, &orient, scale, mapName );
			}
			entitySourceBrushes++;
		} else {
			e = ParseEpair( (char *)token, (char **)data_p );
			e->next = mapent->epairs;
			mapent->epairs = e;
		}
	} while ( 1 );

	MoveBrushesToWorld( mapent, -1 );
	return qtrue;
}

/*
=============
LoadModelCollMap
=============
*/
static void LoadModelCollMap( const char *collmapPath, const char *modelName, const vec3_t origin, const vec3_t angles, float scale ) {
	void		*buffer;
	const char	*data;
	const char	*token;

	if ( LoadFile( collmapPath, &buffer ) < 0 ) {
		_printf( "WARNING: No collision map file for misc_model \"%s\"\n", modelName );
		return;
	}

	BeginMapParse( collmapPath );
	data = buffer;
	token = Com_Parse( &data );
	if ( strcmp( token, "iwmap" ) ) {
		Error( "collmap '%s' is missing 'iwmap' version specification\n", collmapPath );
	}
	token = Com_Parse( &data );
	if ( atoi( token ) != 4 ) {
		Error( "collmap '%s' is version '%s'; should be version '%i'\n", collmapPath, token, 4 );
	}
	while ( ParseCollMapEntity( modelName, &data, origin, angles, scale ) ) {
	}
	EndMapParse();
	free( buffer );
}

/*
=============
ProcessMapModels
=============
*/
static void ProcessMapModels( void ) {
	int			entityNum;
	entity_t	*entity;
	const char	*model;
	char		name[1024];
	char		collmapPath[1024];
	vec3_t		origin, angles;
	float		modelscale;

	for ( entityNum = 1 ; entityNum < num_entities ; entityNum++ ) {
		entity = &entities[entityNum];
		if ( !I_stricmp( "misc_model", ValueForKey( entity, "classname" ) ) ) {
			model = ValueForKey( entity, "model" );
			if ( model[0] ) {
				ExtractFileName( model, name );
				sprintf( collmapPath, "%s/%s.map", ExpandPath( "collmaps" ), name );
				GetVectorForKey( entity, "origin", origin );
				GetVectorForKey( entity, "angles", angles );
				modelscale = FloatForKey( entity, "modelscale" );
				if ( modelscale <= 0.001f ) {
					modelscale = 1.0f;
				}
				LoadModelCollMap( collmapPath, model, origin, angles, modelscale );
			}
		}
	}
}

/*
=============
ParseVehicleCollMap
=============
*/
static int ParseVehicleCollMap( const char **data_p, const char *vehicleName ) {
	const char		*token;
	orientation_t	orient;

	token = Com_Parse( data_p );
	if ( strcmp( token, "iwmap" ) ) {
		Error( "'%s' is missing 'iwmap' version specification\n", vehicleName );
	}
	token = Com_Parse( data_p );
	if ( atoi( token ) != 4 ) {
		Error( "'%s' is version '%s'; should be version '%i'\n", vehicleName, token, 4 );
	}

	token = Com_Parse( data_p );
	if ( !token[0] ) {
		return 0;
	}
	if ( strcmp( token, "{" ) ) {
		Error( "ParseVehicleCollMap: { not found, found %s on line %d", token, Com_GetCurrentParseLine() );
	}

	if ( num_entities == MAX_MAP_ENTITIES ) {
		Error( "num_entities == MAX_MAP_ENTITIES" );
	}

	entitySourceBrushes = 0;
	mapent = &entities[num_entities];
	memset( mapent, 0, sizeof( *mapent ) );
	currentEntNum++;
	num_entities++;

	Vec3Set( orient.origin, 0, 0, 0 );
	Vec3Set( orient.axis[0], 1, 0, 0 );
	Vec3Set( orient.axis[1], 0, 1, 0 );
	Vec3Set( orient.axis[2], 0, 0, 1 );

	do {
		token = Com_Parse( data_p );
		if ( !token[0] ) {
			Error( "ParseVehicleCollMap: EOF without closing brace" );
		}
		if ( !strcmp( token, "}" ) ) {
			break;
		}

		if ( !strcmp( token, "{" ) ) {
			token = Com_Parse( data_p );
			if ( !token[0] ) {
				break;
			}

			if ( !strcmp( token, "curve" ) ) {
				Error( "cannot have curves in collision maps" );
			} else if ( !strcmp( token, "mesh" ) ) {
				Error( "cannot have patch terrain in collision maps" );
			} else {
				Com_UngetToken();
				ParseBrush( data_p, &orient, 1.0f, vehicleName );
			}
			entitySourceBrushes++;
		} else {
			ParseEpair( (char *)token, (char **)data_p );
		}
	} while ( 1 );

	SetKeyValue( &entities[num_entities - 1], "targetname", vehicleName );
	SetKeyValue( &entities[num_entities - 1], "classname", "script_vehicle_collmap" );
	return 1;
}

/*
=============
ProcessVehicleCollisionMaps
=============
*/
static void ProcessVehicleCollisionMaps( void ) {
	int			entityNum, i;
	entity_t	*entity;
	const char	*model;
	char		name[1024];
	char		collmapPath[1024];
	void		*buffer;
	const char	*data;

	for ( entityNum = 1 ; entityNum < num_entities ; entityNum++ ) {
		entity = &entities[entityNum];
		if ( !I_stricmp( "script_vehicle", ValueForKey( entity, "classname" ) ) ) {
			model = ValueForKey( entity, "model" );
			if ( model[0] ) {
				ExtractFileName( model, name );
				sprintf( collmapPath, "%s%s.map", ExpandPath( "collmaps/" ), name );
				for ( i = 0 ; i < num_entities ; i++ ) {
					if ( entityNum == i ) {
						continue;
					}
					if ( !I_stricmp( "script_vehicle_collmap", ValueForKey( &entities[i], "classname" ) )
						&& !I_stricmp( model, ValueForKey( &entities[i], "targetname" ) ) ) {
						break;
					}
				}
				if ( i == num_entities ) {
					if ( LoadFile( collmapPath, &buffer ) < 0 ) {
						_printf( "WARNING: No collision map file for script_vehicle \"%s\"\n", name );
					} else {
						BeginMapParse( collmapPath );
						data = buffer;
						ParseVehicleCollMap( &data, model );
						EndMapParse();
					}
				}
			}
		}
	}
}

/*
================
TestExpandBrushes

Expands all the brush planes and saves a new map out to
allow visual inspection of the clipping bevels
================
*/
#line 1676
void TestExpandBrushes( void ) {
	side_t		*s;
	int			i;
	bspbrush_t	*brush, *list, *copy;
	vec_t		dist;
	plane_t		*plane;
	float		expandXY, expandZ;

	if ( testExpand == TEST_EXPAND_PLAYER ) {
		expandXY = 15;
		expandZ = 20;
	} else {
		assertWithInt( testExpand == TEST_EXPAND_POINT, testExpand );
		expandXY = 0;
		expandZ = 0;
	}

	list = NULL;

	for ( brush = entities[0].brushes ; brush ; brush = brush->next ) {
		copy = CopyBrushCollisionSides( brush );
		copy->next = list;
		list = copy;

		// expand all the planes
		for ( i = 0 ; i < copy->sideCount ; i++ ) {
			s = copy->sides + i;
			plane = &mapplanes[s->planenum];
			dist = fabs( expandZ * plane->normal[2] ) + plane->dist + expandXY;
			s->planenum = FindFloatPlane( plane->normal, dist );
		}
	}

	WriteBspBrushMap( "expanded.map", list );

	Error( "can't proceed after writing expanded.map" );
}

/*
================
ParseMapFile
================
*/
void ParseMapFile( const char *filename, const char *mapName, char *buffer, const orientation_t *orient, float scale, int prefabIndex ) {
	const char	*data;
	const char	*token;
	int			oldEntNum;

	data = buffer;
	token = Com_Parse( &data );
	if ( strcmp( token, "iwmap" ) ) {
		Error( "'%s' is missing 'iwmap' version specification\n", filename );
	}
	token = Com_Parse( &data );
	if ( atoi( token ) != 4 ) {
		Error( "'%s' is version '%s'; should be version '%i'\n", filename, token, 4 );
	}

	oldEntNum = currentEntNum;
	currentEntNum = 0;
	while ( ParseMapEntity( &data, orient, scale, mapName, prefabIndex ) ) {
	}
	currentEntNum = oldEntNum;
}

/*
================
LoadMapFile
================
*/
void LoadMapFile( char *filename ) {
	bspbrush_t		*b;
	void			*buffer;
	orientation_t	orient;

	qprintf( "--- LoadMapFile ---\n" );
	_printf( "Loading map file %s\n", filename );

	if ( LoadFile( filename, &buffer ) < 0 ) {
		Error( "file '%s' not found\n", filename );
	}
	BeginMapParse( filename );

	num_entities = 0;
	numMapDrawSurfs = 0;
	c_detail = 0;

	buildBrush = AllocBrush( MAX_BUILD_SIDES );

	Vec3Set( orient.origin, 0, 0, 0 );
	Vec3Set( orient.axis[0], 1, 0, 0 );
	Vec3Set( orient.axis[1], 0, 1, 0 );
	Vec3Set( orient.axis[2], 0, 0, 1 );
	ParseMapFile( filename, strdup( filename ), buffer, &orient, 1.0f, -1 );

	ProcessMapModels();
	ProcessVehicleCollisionMaps();

	ClearBounds( map_mins, map_maxs );
	for ( b = entities[0].brushes ; b ; b = b->next ) {
		AddPointToBounds( b->mins, map_mins, map_maxs );
		AddPointToBounds( b->maxs, map_mins, map_maxs );
	}

	qprintf( "%5i total world brushes\n", CountBrushList( entities[0].brushes ) );
	qprintf( "%5i detail brushes\n", c_detail );
	qprintf( "%5i patches\n", numMapPatches );
	qprintf( "%5i boxbevels\n", c_boxbevels );
	qprintf( "%5i edgebevels\n", c_edgebevels );
	qprintf( "%5i entities\n", num_entities );
	qprintf( "%5i planes\n", nummapplanes );
	qprintf( "%5i areaportals\n", c_areaportals );
	qprintf( "size: %5.0f,%5.0f,%5.0f to %5.0f,%5.0f,%5.0f\n", map_mins[0], map_mins[1], map_mins[2],
		map_maxs[0], map_maxs[1], map_maxs[2] );

	EndMapParse();
}
