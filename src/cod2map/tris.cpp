#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include <d3dx9.h>
#include "tris.h"
extern "C" void		EmitCellPortalsAndOccluders( entity_t *entity, node_t *headnode );
#include "aabbtree.h"
#include "../src/universal/tangentspace.h"

#include <limits.h>
#line 14
// Triangle surfaces and shared properties per cell. Emit triangle soups,
// cull groups and reordered vertices.

#line 19
#define	TRIS_MAX_CELL_LISTS		0xC00
#define	MAX_TRIS				0x80000
#define	MAX_TRI_VERTS			0x300000

// The smaller lightmap page dimension sets the coordinate tolerance.
#define	LMAP_PAGE_WIDTH			LIGHTMAP_SIZE
#define	LMAP_PAGE_HEIGHT		1024
#define	LMAP_PAGE_MIN_SIZE		((LMAP_PAGE_WIDTH < LMAP_PAGE_HEIGHT) ? LMAP_PAGE_WIDTH : LMAP_PAGE_HEIGHT)


struct triVert_t
{
	vec3_t				xyz;
	vec3_t				snappedXyz;
	vec2_t				st;
	vec2_t				lmap;
	vec3_t				normal;
	byte				color[4];
	vec3_t				smoothedNormal;
	float				smoothAngle;
};

struct triRecord_t
{
	int					cellIndex;
	int					cullGroupIndex;
	shaderInfo_t		*si;
	int					lightmapNum;
	int					vertIndex[3];
	float				texVecs[2][4];
	float				lmapVecs[2][4];
	float				colorVecs[4][4];
	int					triGroupId;
};

struct TriGlobals
{
	int					transientMode;
	vec3_t				cellBounds[TRIS_MAX_CELL_LISTS][2];
	triSurf_t			*cellSurfs[TRIS_MAX_CELL_LISTS];
	triSurfProps_t		*propsList;
	int					surfCount;
	triRecord_t			tris[MAX_TRIS];
	triVert_t			verts[MAX_TRI_VERTS];
	int					triCount;
	int					vertCount;
	int					originalVertCount;
	const int			*indexMap;
	int					unknown74;
	int					selfTJunctionCount;
	int					unmergeableVertCount;
	int					unknown80;
	int					degenerateTriCount;
};

TriGlobals triGlob = {0};

extern "C" float	brushSmoothAngle = 1.0f;
extern "C" float	curveSmoothAngle = 0.01f;
extern "C" float	terrainSmoothAngle = 0.01f;

static double		trisStepStartTime;

void ValidateTriLmapCoords( const winding_t *w, const triSurfProps_t *props );
#line 82
static int TrisGetCellListCount( void )
{
	if ( entity_num > 0 )
		return 1;
	return numCells + numCullGroups;
}

int GetTrisTransientMode( void )
{
	return triGlob.transientMode;
}

#line 164

#line 182
#line 196
void SetTrisTransientMode( int mode, qboolean keepTransients )
{
	int			cellIndex;
	triSurf_t	*surf;

	assert( mode == TRIS_TRANSIENT_NONE || triGlob.transientMode == TRIS_TRANSIENT_NONE );
	triGlob.transientMode = mode;
	if ( keepTransients )
		return;
	for ( cellIndex = 0; cellIndex < TrisGetCellListCount(); cellIndex++ )
	{
		for ( surf = triGlob.cellSurfs[cellIndex]; surf; surf = surf->visGroupNext )
			surf->transient.wOrig = NULL;
	}
}

#line 216
void FreeTriVerts( triVerts_t *verts )
{
	assert( verts );
	FreeWinding( verts->w );
	delete[] verts->auxData;
	verts->w = NULL;
	verts->auxData = NULL;
}

#line 227
void CopyTriVerts( const triVerts_t *from, int auxElemSize, triVerts_t *to )
{
	assert( from );
	assert( from->w );
	assert( from->auxData || auxElemSize == 0 );
	to->w = CopyWinding( from->w );
	if ( auxElemSize )
	{
		to->auxData = new byte[auxElemSize * to->w->numpoints];
		memcpy( to->auxData, from->auxData, auxElemSize * to->w->numpoints );
	}
	else
	{
		to->auxData = NULL;
	}
}

#line 246
void NullLerpAuxDataCallback( const void *auxData0, const void *auxData1, double lerp, void *auxDataOut )
{
	sanityCheckFail( "NullLerpAuxDataCallback called" );
}

void ( *lerpAuxDataCallback )( const void *auxData0, const void *auxData1, double lerp, void *auxDataOut ) = NullLerpAuxDataCallback;

#line 267
void ClipTriVertsEpsilon( const triVerts_t *in, int auxElemSize, const vec3_t normal, float dist, float epsilon, triVerts_t *front, triVerts_t *back )
{
	double		dists[MAX_POINTS_ON_WINDING + 4];
	int			sides[MAX_POINTS_ON_WINDING + 4];
	int			counts[SIDE_CROSS + 1];
	double		dot;
	int			i;
	int			j;
	const float	*p1;
	const float	*p2;
	vec3_t		mid;
	const winding_t	*w;
	winding_t	*f;
	winding_t	*b;
	byte		*fAuxData;
	byte		*bAuxData;
	int			maxPts;
	bool		exactAxialPlane;
	int			axialPlaneAxis;
	float		axialPlaneDist;
	double		lerp;
	const byte	*auxData0;
	const byte	*auxData1;

	assert( in );
	assert( in->w );
	assert( normal );
	assert( Vec3LengthSq( normal ) > 0 );
	assert( front );
	assert( back );

	w = in->w;
	counts[SIDE_ON] = counts[SIDE_BACK] = counts[SIDE_FRONT] = 0;

	// determine sides for each point
	for ( i = 0; i < w->numpoints; i++ )
	{
		dot = DotProduct( w->p[i], normal );
		dot -= dist;
		dists[i] = dot;
		if ( dot > epsilon )
			sides[i] = SIDE_FRONT;
		else if ( dot < -epsilon )
			sides[i] = SIDE_BACK;
		else
			sides[i] = SIDE_ON;
		counts[sides[i]]++;
	}
	sides[i] = sides[0];
	dists[i] = dists[0];

	front->w = NULL;
	front->auxData = NULL;
	back->w = NULL;
	back->auxData = NULL;

	if ( !counts[SIDE_FRONT] )
	{
		CopyTriVerts( in, auxElemSize, back );
		return;
	}
	if ( !counts[SIDE_BACK] )
	{
		CopyTriVerts( in, auxElemSize, front );
		return;
	}

	// avoid round off error when possible
	exactAxialPlane = true;
	axialPlaneAxis = -1;
	axialPlaneDist = 0;
	for ( j = 0; j < 3; j++ )
	{
		if ( normal[j] == 1 )
		{
			axialPlaneAxis = j;
			axialPlaneDist = dist;
		}
		else if ( normal[j] == -1 )
		{
			axialPlaneAxis = j;
			axialPlaneDist = -dist;
		}
		else if ( normal[j] != 0 )
		{
			exactAxialPlane = false;
			break;
		}
	}
#line 360
	assertWithInt( !exactAxialPlane || (axialPlaneAxis >= 0 && axialPlaneAxis < 3), axialPlaneAxis );

	maxPts = w->numpoints + 4;	// cant use counts[0]+2 because of fp grouping errors
	f = AllocWinding( maxPts );
	b = AllocWinding( maxPts );
	if ( auxElemSize )
	{
		fAuxData = new byte[maxPts * auxElemSize];
		bAuxData = new byte[maxPts * auxElemSize];
	}
	else
	{
		fAuxData = NULL;
		bAuxData = NULL;
	}

	for ( i = 0; i < w->numpoints; i++ )
	{
		p1 = w->p[i];

		if ( sides[i] == SIDE_ON )
		{
			Vec3Copy( p1, f->p[f->numpoints] );
			Vec3Copy( p1, b->p[b->numpoints] );
			if ( auxElemSize )
			{
				CopyAuxData( auxElemSize, in->auxData, i, 1, fAuxData, f->numpoints );
				CopyAuxData( auxElemSize, in->auxData, i, 1, bAuxData, b->numpoints );
			}
			f->numpoints++;
			b->numpoints++;
			continue;
		}

		if ( sides[i] == SIDE_FRONT )
		{
			Vec3Copy( p1, f->p[f->numpoints] );
			CopyAuxData( auxElemSize, in->auxData, i, 1, fAuxData, f->numpoints );
			f->numpoints++;
		}
		if ( sides[i] == SIDE_BACK )
		{
			Vec3Copy( p1, b->p[b->numpoints] );
			CopyAuxData( auxElemSize, in->auxData, i, 1, bAuxData, b->numpoints );
			b->numpoints++;
		}

		if ( sides[i + 1] == SIDE_ON || sides[i + 1] == sides[i] )
			continue;

		// generate a split point
		p2 = w->p[(i + 1) % w->numpoints];

		for ( j = 0; j < 3; j++ )
			mid[j] = (p2[j] * dists[i] - p1[j] * dists[i + 1]) / (dists[i] - dists[i + 1]);
		if ( exactAxialPlane )
			mid[axialPlaneAxis] = axialPlaneDist;

		Vec3Copy( mid, f->p[f->numpoints] );
		Vec3Copy( mid, b->p[b->numpoints] );
		if ( auxElemSize )
		{
			auxData0 = (const byte *)in->auxData + i * auxElemSize;
			auxData1 = (const byte *)in->auxData + (i + 1) % w->numpoints * auxElemSize;
			lerp = dists[i] / (dists[i] - dists[i + 1]);
			lerpAuxDataCallback( auxData0, auxData1, lerp, fAuxData + f->numpoints * auxElemSize );
			lerpAuxDataCallback( auxData0, auxData1, lerp, bAuxData + b->numpoints * auxElemSize );
		}
		f->numpoints++;
		b->numpoints++;
	}

#line 433
	assertMsg( f->numpoints <= maxPts, va( "%i > %i", f->numpoints, maxPts ) );
	assertMsg( b->numpoints <= maxPts, va( "%i > %i", b->numpoints, maxPts ) );
	assertWithInt( f->numpoints <= MAX_POINTS_ON_WINDING, f->numpoints );
	assertWithInt( b->numpoints <= MAX_POINTS_ON_WINDING, b->numpoints );

	front->w = f;
	front->auxData = fAuxData;
	back->w = b;
	back->auxData = bAuxData;
}

#line 472
triSurf_t *AllocTriSurf( winding_t *w, void *auxData, int auxElemSize, triSurfProps_t *props )
{
	triSurf_t	*surf;

	ValidateTriLmapCoords( w, props );
	surf = new triSurf_t;
	memset( surf, 0, sizeof( *surf ) );
	surf->auxElemSize = auxElemSize;
	surf->verts.w = w;
	surf->verts.auxData = auxData;
	surf->props = props;
	triGlob.surfCount++;
	return surf;
}

#line 485
triSurf_t *CopyTriSurf( const triSurf_t *surf )
{
	winding_t	*w;
	void		*auxData;
	int			auxDataSize;
	triSurf_t	*copy;

	w = CopyWinding( surf->verts.w );
	if ( surf->auxElemSize )
	{
		auxDataSize = surf->auxElemSize * surf->verts.w->numpoints;
		auxData = new byte[auxDataSize];
		memcpy( auxData, surf->verts.auxData, auxDataSize );
	}
	else
	{
		auxData = NULL;
	}
	copy = AllocTriSurf( w, auxData, surf->auxElemSize, surf->props );
	Vec3Copy( surf->mins, copy->mins );
	Vec3Copy( surf->maxs, copy->maxs );
	sanityCheck( surf->holeCount == 0 );
	return copy;
}

#line 511
triSurf_t *AddTriSurfToList( winding_t *w, void *auxData, int auxElemSize, triSurfProps_t *props, triSurf_t **listHead )
{
	triSurf_t	*surf;

	assert( listHead );
	surf = AllocTriSurf( w, auxData, auxElemSize, props );
	surf->visGroupPrev = NULL;
	surf->visGroupNext = *listHead;
	if ( surf->visGroupNext )
		surf->visGroupNext->visGroupPrev = surf;
	*listHead = surf;
	return surf;
}

#line 576
triSurf_t *InsertTriSurfAfter( triVerts_t verts, int auxElemSize, triSurfProps_t *props, triSurf_t *prev )
{
	triSurf_t	*surf;

	assert( prev );
	surf = AllocTriSurf( verts.w, verts.auxData, auxElemSize, props );
	surf->visGroupPrev = prev;
	surf->visGroupNext = prev->visGroupNext;
	prev->visGroupNext = surf;
	if ( surf->visGroupNext )
		surf->visGroupNext->visGroupPrev = surf;
	return surf;
}

#line 510
int GetTriSurfCount( void )
{
	return triGlob.surfCount;
}

void ForEachTriSurf( void (*callback)( triSurf_t *surf, bool isSelected ), const triSurf_t *selected )
{
	int			cellCount;
	int			cellIndex;
	triSurf_t	*surf;

	cellCount = TrisGetCellListCount();
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
	{
		for ( surf = triGlob.cellSurfs[cellIndex]; surf; surf = surf->visGroupNext )
			callback( surf, surf == selected );
	}
}

#line 511
#line 528
void UnlinkTriSurf( triSurf_t *surf, triSurf_t **listHead )
{
	assert( surf );
	if ( surf->visGroupPrev )
		surf->visGroupPrev->visGroupNext = surf->visGroupNext;
	else if ( listHead )
		*listHead = surf->visGroupNext;
	if ( surf->visGroupNext )
		surf->visGroupNext->visGroupPrev = surf->visGroupPrev;
	surf->visGroupPrev = NULL;
	surf->visGroupNext = NULL;
	UnlinkTriSurfFromGridTree( surf );
}

void FreeTriSurf( triSurf_t *surf )
{
	int		holeIndex;

	if ( surf->verts.w )
		FreeWinding( surf->verts.w );
	delete[] surf->verts.auxData;
	if ( triGlob.transientMode == TRIS_TRANSIENT_WORIG && surf->transient.wOrig )
		FreeWinding( surf->transient.wOrig );
	if ( surf->holeCount )
	{
		for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		{
			FreeWinding( surf->holes[holeIndex].w );
			delete[] surf->holes[holeIndex].auxData;
		}
		delete[] surf->holes;
	}
	delete surf;
	triGlob.surfCount--;
}

#line 511

#line 525
#line 576
#line 589
#include "../common/q_round.h"
#line 593
void FilterTriSurfIntoTree( winding_t *w, triSurfProps_t *props, node_t *node )
{
	plane_t		*plane;
	int			side;
	winding_t	*back;
	vec3_t		backNormal;

	if ( node->cellnum != CELLNUM_UNKNOWN )
	{
		if ( node->cellnum != CELLNUM_SOLID )
		{
			sanityCheckWithInt( node->cellnum >= 0, node->cellnum );
			AddTriSurfToList( w, NULL, 0, props, &triGlob.cellSurfs[node->cellnum] );
		}
		else
		{
			FreeWinding( w );
		}
		return;
	}

	assert( node->planenum != PLANENUM_LEAF );
	plane = &mapplanes[node->planenum];
	side = WindingOnPlaneSide( w, plane->normal, plane->dist );
	if ( side == SIDE_ON )
	{
		if ( Vec3Dot( plane->normal, props->plane ) > 0 )
			side = SIDE_FRONT;
		else
			side = SIDE_BACK;
	}
	if ( side == SIDE_FRONT )
	{
		FilterTriSurfIntoTree( w, props, node->children[0] );
		return;
	}
	if ( side == SIDE_BACK )
	{
		FilterTriSurfIntoTree( w, props, node->children[1] );
		return;
	}
	back = CopyWinding( w );
	Vec3Negate( plane->normal, backNormal );
	ChopWindingInPlace( &back, backNormal, -plane->dist, 0.1f );
	ChopWindingInPlace( &w, plane->normal, plane->dist, 0.1f );
	FilterTriSurfIntoTree( w, props, node->children[0] );
	FilterTriSurfIntoTree( back, props, node->children[1] );
}

static void EmitTriVerts( const winding_t *wOrig, const winding_t *w, const triSurfProps_t *props, int i0, int i1, int i2, int cellIndex, int cullGroupIndex, const vec4_t plane )
{
	float		texVecs[2][4];
	triVert_t	*vert;
	int			vertIndex;

	if ( triGlob.triCount >= MAX_TRIS )
		Error( "MAX_MAP_TRIANGLES (%i) exceeded\n", MAX_TRIS );
	if ( triGlob.vertCount + 3 > MAX_TRI_VERTS )
		Error( "MAX_MAP_VERTEXES (%i) exceeded\n", MAX_TRI_VERTS );
	Vec4Copy( props->texVecs[0], texVecs[0] );
	Vec4Copy( props->texVecs[1], texVecs[1] );
	if ( !props->si->centerTexCoords )
	{
		texVecs[0][3] -= FastFloor( texVecs[0][3] );
		texVecs[1][3] -= FastFloor( texVecs[1][3] );
	}
	vert = &triGlob.verts[triGlob.vertCount];
	Vec3Copy( wOrig->p[i0], vert[0].xyz );
	Vec3Copy( wOrig->p[i1], vert[1].xyz );
	Vec3Copy( wOrig->p[i2], vert[2].xyz );
	for ( vertIndex = 0; vertIndex < 3; vertIndex++ )
	{
		vert[vertIndex].st[0] = Vec3Dot( vert[vertIndex].xyz, texVecs[0] ) + texVecs[0][3];
		vert[vertIndex].st[1] = Vec3Dot( vert[vertIndex].xyz, texVecs[1] ) + texVecs[1][3];
		vert[vertIndex].lmap[0] = Vec3Dot( vert[vertIndex].xyz, props->lmapVecs[0] ) + props->lmapVecs[0][3];
		vert[vertIndex].lmap[1] = Vec3Dot( vert[vertIndex].xyz, props->lmapVecs[1] ) + props->lmapVecs[1][3];
		Vec3Copy( plane, vert[vertIndex].normal );
		vert[vertIndex].smoothAngle = props->smoothAngle;
		vert[vertIndex].color[0] = max( 0, min( 255, FastRound( Vec3Dot( vert[vertIndex].xyz, props->colorVecs[0] ) + props->colorVecs[0][3] ) ) );
		vert[vertIndex].color[1] = max( 0, min( 255, FastRound( Vec3Dot( vert[vertIndex].xyz, props->colorVecs[1] ) + props->colorVecs[1][3] ) ) );
		vert[vertIndex].color[2] = max( 0, min( 255, FastRound( Vec3Dot( vert[vertIndex].xyz, props->colorVecs[2] ) + props->colorVecs[2][3] ) ) );
		vert[vertIndex].color[3] = max( 0, min( 255, FastRound( Vec3Dot( vert[vertIndex].xyz, props->colorVecs[3] ) + props->colorVecs[3][3] ) ) );
		if ( vert[vertIndex].lmap[0] < 0 )
			vert[vertIndex].lmap[0] = 0;
		else if ( vert[vertIndex].lmap[0] > 1 )
			vert[vertIndex].lmap[0] = 1;
		if ( vert[vertIndex].lmap[1] < 0 )
			vert[vertIndex].lmap[1] = 0;
		else if ( vert[vertIndex].lmap[1] > 1 )
			vert[vertIndex].lmap[1] = 1;
	}
	Vec3Copy( w->p[i0], vert[0].xyz );
	Vec3Copy( w->p[i1], vert[1].xyz );
	Vec3Copy( w->p[i2], vert[2].xyz );
	triGlob.tris[triGlob.triCount].cellIndex = cellIndex;
	triGlob.tris[triGlob.triCount].cullGroupIndex = cullGroupIndex;
	triGlob.tris[triGlob.triCount].si = props->si;
	triGlob.tris[triGlob.triCount].lightmapNum = props->lightmapNum;
	triGlob.tris[triGlob.triCount].vertIndex[0] = triGlob.vertCount;
	triGlob.tris[triGlob.triCount].vertIndex[1] = triGlob.vertCount + 1;
	triGlob.tris[triGlob.triCount].vertIndex[2] = triGlob.vertCount + 2;
	Vec4Copy( texVecs[0], triGlob.tris[triGlob.triCount].texVecs[0] );
	Vec4Copy( texVecs[1], triGlob.tris[triGlob.triCount].texVecs[1] );
	Vec4Copy( props->lmapVecs[0], triGlob.tris[triGlob.triCount].lmapVecs[0] );
	Vec4Copy( props->lmapVecs[1], triGlob.tris[triGlob.triCount].lmapVecs[1] );
	Vec4Copy( props->colorVecs[0], triGlob.tris[triGlob.triCount].colorVecs[0] );
	Vec4Copy( props->colorVecs[1], triGlob.tris[triGlob.triCount].colorVecs[1] );
	Vec4Copy( props->colorVecs[2], triGlob.tris[triGlob.triCount].colorVecs[2] );
	Vec4Copy( props->colorVecs[3], triGlob.tris[triGlob.triCount].colorVecs[3] );
	triGlob.triCount++;
	triGlob.vertCount += 3;
}

#line 746
void FreeTriSurfProps( void )
{
	triSurfProps_t	*props;
	triSurfProps_t	*next;

	for ( props = triGlob.propsList; props; props = next )
	{
		next = props->next;
		delete props;
	}
	triGlob.propsList = NULL;
}

static bool TexVecsMatchAtPoint( const vec3_t xyz, const float *vecs0, const float *vecs1, float epsilon )
{
	float delta = Vec3Dot( xyz, vecs0 ) + vecs0[3] - ( Vec3Dot( xyz, vecs1 ) + vecs1[3] );
#line 764
	if ( delta * delta <= epsilon )
		return true;
	return false;
}

static bool TexCoordsMatchAtPoint( const vec3_t xyz, const float *vecs0, const float *vecs1, int texSize, float epsilon, bool allowWrap )
{
	float	delta;

	delta = fabs( Vec3Dot( xyz, vecs0 ) + vecs0[3] - ( Vec3Dot( xyz, vecs1 ) + vecs1[3] ) ) * texSize;
	if ( delta <= epsilon )
		return true;
	if ( !allowWrap )
		return false;
	if ( fabs( delta - texSize ) <= epsilon )
		return true;
	return false;
}

bool TriPlanesMatch( const vec4_t plane0, const vec4_t plane1 )
{
	if ( Vec3Dot( plane0, plane1 ) < 0.999f )
		return false;
	if ( fabs( plane0[3] - plane1[3] ) > 0.001f )
		return false;
	return true;
}

static int CountCoalesceChain( const triPropsLink_t *link )
{
	int		count;

	for ( count = 0; link; link = link->next )
		count++;
	return count;
}

static bool CoalesceChainsMatch( const triPropsLink_t *chain0, const triPropsLink_t *chain1, const winding_t *w )
{
	int						linkCount0;
	int						linkCount1;
	bool					used[64];
	const triPropsLink_t	*link0;
	const triPropsLink_t	*link1;
	int						linkIndex;

	linkCount0 = CountCoalesceChain( chain0 );
	linkCount1 = CountCoalesceChain( chain1 );
	if ( linkCount0 != linkCount1 )
		return false;
	if ( linkCount0 > ARRAY_COUNT( used ) )
		return false;
	memset( used, 0, sizeof( used ) );
	for ( link0 = chain0; link0; link0 = link0->next )
	{
		for ( link1 = chain1, linkIndex = 0; ; link1 = link1->next, linkIndex++ )
		{
			if ( !link1 )
				return false;
			if ( !used[linkIndex] && TriSurfPropsMatch( link0->props, link1->props, w ) )
				break;
		}
		used[linkIndex] = true;
	}
	return true;
}

bool TriSurfPropsMatch( const triSurfProps_t *props0, const triSurfProps_t *props1, const winding_t *w )
{
	int		pointIndex;
	float	dist;

	if ( props0 == props1 )
		return true;
	if ( props0->coalesceChain && props1->coalesceChain )
		return CoalesceChainsMatch( props0->coalesceChain, props1->coalesceChain, w );
	if ( props0->coalesceChain
		|| props1->coalesceChain
		|| props0->si != props1->si
		|| props0->lightmapNum != props1->lightmapNum
		|| props0->noDraw != props1->noDraw
		|| props0->twoSided != props1->twoSided
		|| Vec3Dot( props0->plane, props1->plane ) < 0.9f )
		return false;
	for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
	{
		dist = Vec3Dot( w->p[pointIndex], props1->plane ) - props1->plane[3];
		if ( dist * dist > 0.0001f )
			return false;
		dist = Vec3Dot( w->p[pointIndex], props0->plane ) - props0->plane[3];
		if ( dist * dist > 0.0001f )
			return false;
		if ( !TexCoordsMatchAtPoint( w->p[pointIndex], props0->texVecs[0], props1->texVecs[0], props1->si->width, 0.5f, props1->si->centerTexCoords == 0 )
			|| !TexCoordsMatchAtPoint( w->p[pointIndex], props0->texVecs[1], props1->texVecs[1], props1->si->height, 0.5f, props1->si->centerTexCoords == 0 )
			|| ( props1->lightmapNum != 31
				&& ( !TexVecsMatchAtPoint( w->p[pointIndex], props0->lmapVecs[0], props1->lmapVecs[0], 1.0f / ( 1 << 20 ) )
				|| !TexVecsMatchAtPoint( w->p[pointIndex], props0->lmapVecs[1], props1->lmapVecs[1], 1.0f / ( 1 << 20 ) ) ) ) )
			return false;
		if ( !TexVecsMatchAtPoint( w->p[pointIndex], props0->colorVecs[0], props1->colorVecs[0], 0.25f )
			|| !TexVecsMatchAtPoint( w->p[pointIndex], props0->colorVecs[1], props1->colorVecs[1], 0.25f )
			|| !TexVecsMatchAtPoint( w->p[pointIndex], props0->colorVecs[2], props1->colorVecs[2], 0.25f )
			|| !TexVecsMatchAtPoint( w->p[pointIndex], props0->colorVecs[3], props1->colorVecs[3], 0.25f ) )
			return false;
	}
	return true;
}

bool TriSurfsMatch( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	return TriSurfPropsMatch( surf0->props, surf1->props, surf1->verts.w );
}
#include "../common/byte4copy.h"

#line 876
#line 926
static triSurfProps_t *AllocTriSurfProps( const vec4_t plane, shaderInfo_t *si, const float texVecs[2][4], const float lmapVecs[2][4], const float colorVecs[4][4], int lightmapNum, unsigned int toolFlags, float smoothAngle )
{
	triSurfProps_t	*props;

	assert( plane );
	assert( si );
	assert( texVecs );
	assert( lmapVecs );
	assert( colorVecs );
	props = new triSurfProps_t;
	props->si = si;
	props->gridSize = si->subdivisions;
	props->twoSided = ( toolFlags >> 8 ) & 1;
	props->noDraw = si->noDraw != 0;
	props->lightmapNum = lightmapNum;
	props->smoothAngle = smoothAngle;
	Vec4Copy( plane, props->plane );
	Vec4Copy( texVecs[0], props->texVecs[0] );
	Vec4Copy( texVecs[1], props->texVecs[1] );
	Vec4Copy( lmapVecs[0], props->lmapVecs[0] );
	Vec4Copy( lmapVecs[1], props->lmapVecs[1] );
	Vec4Copy( colorVecs[0], props->colorVecs[0] );
	Vec4Copy( colorVecs[1], props->colorVecs[1] );
	Vec4Copy( colorVecs[2], props->colorVecs[2] );
	Vec4Copy( colorVecs[3], props->colorVecs[3] );
	props->coalesceChain = NULL;
	props->next = triGlob.propsList;
	triGlob.propsList = props;
	if ( !si->centerTexCoords )
	{
		props->texVecs[0][3] -= FastFloor( props->texVecs[0][3] );
		props->texVecs[1][3] -= FastFloor( props->texVecs[1][3] );
	}
	return props;
}

#line 967
triSurfProps_t *CopyTriSurfProps( const triSurfProps_t *props )
{
	triSurfProps_t	*copy;

	assert( props );
	assert( props->coalesceChain == NULL );
	copy = new triSurfProps_t;
	if ( !copy )
		Error( "Out of memory: couldn't allocate %i bytes for surface properties\n", sizeof( *copy ) );
	memcpy( copy, props, sizeof( *copy ) );
	copy->next = triGlob.propsList;
	triGlob.propsList = copy;
	return copy;
}

#line 986
static triSurfProps_t *AllocTriSurfPropsForDrawSurf( const mapDrawSurface_t *ds, const vec4_t plane, float smoothAngle, const float texVecs[2][4], const float lmapVecs[2][4], const float colorVecs[4][4] )
{
	assert( ds );
	return AllocTriSurfProps( plane, ds->mtlTex, texVecs, lmapVecs, colorVecs, ds->lightmapNum, ds->toolFlags, smoothAngle );
}


triSurfProps_t *AllocShadowCasterTriSurfProps( winding_t *w )
{
	shaderInfo_t	*si;
	vec4_t			plane;
	static const float zeroVecs[4][4] = { 0 };

	si = ShaderInfoForShader( "shadowcaster" );
	si->noDraw = 0;
	PlaneFromPointList( w->numpoints, w->p, plane, &plane[3] );
	return AllocTriSurfProps( plane, si, zeroVecs, zeroVecs, zeroVecs, 31, 0, 0 );
}

#line 720
void EmitTesselatedTri( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex )
{
	const winding_t			*w;
	vec4_t					plane;
	const winding_t			*wOrig;
	const triSurfProps_t	*props;
	const triPropsLink_t	*link;

	assert( surf );
	assert( surf->verts.w );
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );
	assert( surf->transient.wOrig );
	w = surf->verts.w;
	if ( !PlaneFromPoints( plane, w->p[i0], w->p[i1], w->p[i2] ) )
		return;
	wOrig = surf->transient.wOrig;
	props = surf->props;
	if ( !props->coalesceChain )
	{
		EmitTriVerts( wOrig, w, props, i0, i1, i2, cellIndex, cullGroupIndex, plane );
		return;
	}
	for ( link = props->coalesceChain; link; link = link->next )
		EmitTriVerts( wOrig, w, link->props, i0, i1, i2, cellIndex, cullGroupIndex, plane );
}

#line 1014
int FindWindingCell_r( winding_t *w, const triSurfProps_t *props, node_t *node )
{
	plane_t			*plane;
	int				side;
	winding_t		*chopped;
	int				frontCell;
	int				backCell;
	vec3_t			backNormal;

	if ( node->cellnum != CELLNUM_UNKNOWN )
		return node->cellnum;
	assert( node->planenum != PLANENUM_LEAF );
	plane = &mapplanes[node->planenum];
	side = WindingOnPlaneSide( w, plane->normal, plane->dist );

	if ( side == SIDE_ON )
	{
		if ( DotProduct( props->plane, plane->normal ) > 0 )
			side = SIDE_FRONT;
		else
			side = SIDE_BACK;
	}

	if ( side == SIDE_FRONT )
		return FindWindingCell_r( w, props, node->children[0] );
	if ( side == SIDE_BACK )
		return FindWindingCell_r( w, props, node->children[1] );

	assert( side == SIDE_CROSS );
	chopped = CopyWinding( w );
	ChopWindingInPlace( &chopped, plane->normal, plane->dist, 0.1f );
	frontCell = FindWindingCell_r( chopped, props, node->children[0] );
	FreeWinding( chopped );
	if ( frontCell == CELLNUM_UNKNOWN )
		return CELLNUM_UNKNOWN;
	chopped = CopyWinding( w );
	Vec3Negate( plane->normal, backNormal );
	ChopWindingInPlace( &chopped, backNormal, -plane->dist, 0.1f );
	backCell = FindWindingCell_r( chopped, props, node->children[1] );
	FreeWinding( chopped );
	if ( frontCell != backCell && backCell != CELLNUM_SOLID )
	{
		if ( frontCell == CELLNUM_SOLID )
			return backCell;
		return CELLNUM_UNKNOWN;
	}
	return frontCell;
}

void TesselateTriSurf( triSurf_t *surf, int cellIndex, int cullGroupIndex, void (*emitTri)( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex ) );

#line 1064
static void TriangulateUnsplittableWinding( tree_t *tree, winding_t *w, triSurfProps_t *props, int cullGroupIndex )
{
	int			cellIndex;
	vec3_t		center;
	int			pointIndex;
	triSurf_t	surf;

	assert( props );
	assert( props->coalesceChain == NULL );
	if ( !entity_num )
	{
		if ( cullGroupIndex >= 0 )
		{
			cellIndex = CELLNUM_UNKNOWN;
		}
		else
		{
			cellIndex = FindWindingCell_r( w, props, tree->headnode );
			if ( cellIndex == CELLNUM_UNKNOWN )
			{
				Vec3Clear( center );
				for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
					Vec3Add( center, w->p[pointIndex], center );
				Vec3Scale( center, 1.0f / w->numpoints, center );
				Error( "unsplittable surface crosses a cell boundary (ref pos = %g %g %g, material = %s)\n", center[0], center[1], center[2], props->si->shader );
			}
		}
	}
	else
	{
		cellIndex = 0;
	}
	SetTrisTransientMode( TRIS_TRANSIENT_WORIG, qtrue );
	surf.auxElemSize = 0;
	surf.verts.w = CopyWinding( w );
	surf.verts.auxData = NULL;
	surf.transient.wOrig = w;
	surf.props = props;
	ClearBounds( surf.mins, surf.maxs );
	for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
		AddPointToBounds( w->p[pointIndex], surf.mins, surf.maxs );
	surf.visGroupNext = NULL;
	surf.visGroupPrev = NULL;
	surf.gridNext = NULL;
	surf.holeCount = 0;
	surf.holes = NULL;
	TesselateTriSurf( &surf, cellIndex, cullGroupIndex, EmitTesselatedTri );
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
}

static void Tris_EmitWindingAsDrawSurf( tree_t *tree, winding_t *w, const vec4_t plane, const mapDrawSurface_t *ds, float smoothAngle, const float texVecs[2][4], const float lmapVecs[2][4], const float colorVecs[4][4] )
{
	triSurfProps_t	*props;

	props = AllocTriSurfPropsForDrawSurf( ds, plane, smoothAngle, texVecs, lmapVecs, colorVecs );
	ValidateTriLmapCoords( w, props );
	if ( ds->mtlTex->autosprite )
	{
		TriangulateUnsplittableWinding( tree, w, props, ds->cullgroup );
	}
	else if ( ds->cullgroup >= 0 )
	{
		AddTriSurfToList( w, NULL, 0, props, &triGlob.cellSurfs[numCells + ds->cullgroup] );
	}
	else if ( entity_num > 0 )
	{
		AddTriSurfToList( w, NULL, 0, props, &triGlob.cellSurfs[0] );
	}
	else
	{
		FilterTriSurfIntoTree( w, props, tree->headnode );
	}
}

static bool LUDecomposition( double a[3][3], int permutation[3] )
{
	double	scale[3];
	int		i;
	int		j;
	int		k;
	double	largest;
	double	value;
	double	sum;
	int		pivot;

	for ( i = 0; i < 3; i++ )
	{
		largest = 0.0;
		for ( j = 0; j < 3; j++ )
		{
			value = fabs( a[i][j] );
			if ( largest < value )
				largest = value;
		}
		if ( largest == 0.0 )
			return false;
		scale[i] = 1.0 / largest;
	}
	pivot = 0;
	for ( j = 0; ; j++ )
	{
		for ( i = 0; i < j; i++ )
		{
			sum = a[i][j];
			for ( k = 0; k < i; k++ )
				sum -= a[i][k] * a[k][j];
			a[i][j] = sum;
		}
		largest = 0.0;
		for ( i = j; i < 3; i++ )
		{
			sum = a[i][j];
			for ( k = 0; k < j; k++ )
				sum -= a[i][k] * a[k][j];
			a[i][j] = sum;
			value = fabs( sum ) * scale[i];
			if ( largest < value )
			{
				largest = value;
				pivot = i;
			}
		}
		if ( a[pivot][j] == 0.0 )
			return false;
		if ( j != pivot )
		{
			for ( k = 0; k < 3; k++ )
			{
				value = a[pivot][k];
				a[pivot][k] = a[j][k];
				a[j][k] = value;
			}
			scale[pivot] = scale[j];
		}
		permutation[j] = pivot;
		if ( j == 2 )
			return true;
		value = 1.0 / a[j][j];
		for ( i = j + 1; i < 3; i++ )
			a[i][j] *= value;
	}
}

// Dead-code reconstruction (not original source). This calculates row * rowSize + col; the surviving LU solver symbols do not name this helper.
int LUMatrixIndex( int row, int col, int rowSize )
{
	return row * rowSize + col;
}

// Dead-code reconstruction (not original source). This performs the same index calculation; no surviving declaration distinguishes its purpose.
int LUVectorIndex( int row, int col, int rowSize )
{
	return row * rowSize + col;
}

static void LUBackSubstitution( const double matrix[3][3], const int permutation[3], double vector[3] )
{
	int		firstNonzero;
	int		row;
	int		column;
	double	sum;

	firstNonzero = -1;
	for ( row = 0; row < 3; row++ )
	{
		sum = vector[permutation[row]];
		vector[permutation[row]] = vector[row];
		if ( firstNonzero >= 0 )
		{
			for ( column = firstNonzero; column <= row - 1; column++ )
				sum -= matrix[row][column] * vector[column];
		}
		else if ( sum != 0.0 )
		{
			firstNonzero = row;
		}
		vector[row] = sum;
	}
	for ( row = 2; row >= 0; row-- )
	{
		sum = vector[row];
		for ( column = row + 1; column < 3; column++ )
			sum -= matrix[row][column] * vector[column];
		vector[row] = sum / matrix[row][row];
	}
}

static void ImproveAnswer( const double originalMatrix[3][3], const double matrix[3][3], const int permutation[3], const double originalVector[3], double solution[3] )
{
	double	residual[3];
	int		row;

	row = 0;
	do
	{
		residual[row] = ( originalMatrix[row][0] * solution[0] - originalVector[row] + originalMatrix[row][1] * solution[1] ) + originalMatrix[row][2] * solution[2];
		row++;
	} while ( row < 3 );
	LUBackSubstitution( matrix, permutation, residual );
	solution[0] -= residual[0];
	solution[1] -= residual[1];
	solution[2] -= residual[2];
}

static void SolveEquations( const double originalMatrix[3][3], const double matrix[3][3], const int permutation[3], float x, float y, float z, float solution[4], int xIndex, int yIndex, int zIndex )
{
	double	vector[3];
	double	originalVector[3];

	vector[0] = x;
	vector[1] = y;
	vector[2] = z;
	originalVector[0] = x;
	originalVector[1] = y;
	originalVector[2] = z;
	LUBackSubstitution( matrix, permutation, vector );
	ImproveAnswer( originalMatrix, matrix, permutation, originalVector, vector );
	solution[xIndex] = (float)vector[0];
	solution[yIndex] = (float)vector[1];
	solution[zIndex] = 0.0f;
	solution[3] = (float)vector[2];
}

static void DeriveTextureVectors( const float *planeNormal, const float *triPositions, const float *texCoords, float texVecs[2][4], const float *lmapCoords, float lmapVecs[2][4], const byte *colors, float colorVecs[4][4] )
{
	int		drop;
	int		axis1;
	int		axis2;
	double	matrix[3][3];
	double	factor[3][3];
	int		permutation[3];
	vec3_t	centroid;

	drop = 0;
	if ( fabs( planeNormal[1] ) > fabs( planeNormal[0] ) )
		drop = 1;
	if ( fabs( planeNormal[2] ) > fabs( planeNormal[drop] ) )
		drop = 2;
	axis1 = ~drop & 1;
	axis2 = ~drop & 2;
	matrix[0][0] = triPositions[axis1];
	matrix[0][1] = triPositions[axis2];
	matrix[0][2] = 1.0;
	matrix[1][0] = triPositions[axis1 + 3];
	matrix[1][1] = triPositions[axis2 + 3];
	matrix[1][2] = 1.0;
	matrix[2][0] = triPositions[axis1 + 6];
	matrix[2][1] = triPositions[axis2 + 6];
	matrix[2][2] = 1.0;
	memcpy( factor, matrix, sizeof( factor ) );
	if ( !LUDecomposition( factor, permutation ) )
	{
		Vec3Add( triPositions, triPositions + 3, centroid );
		Vec3Add( centroid, triPositions + 6, centroid );
		Vec3Scale( centroid, 1.0f / 3.0f, centroid );
		Error( "Degenerate triangle (ie, point or line) given to DeriveTextureVectors; "
			"ref pos = (%.0f %.0f %.0f)\n"
			"This is sometimes caused by improper collapsing of vertices on the boundary "
			"between terrains.  It may also be caused by a bad brush.  Sometimes using "
			"the clipping tool can cause this; hiding all brushes in the area, selecting "
			"complete tall around the point, and pressing 'delete' may fix the problem.\n",
			centroid[0], centroid[1], centroid[2] );
	}
	if ( texCoords )
	{
		SolveEquations( matrix, factor, permutation, texCoords[0], texCoords[2], texCoords[4], texVecs[0], axis1, axis2, drop );
		SolveEquations( matrix, factor, permutation, texCoords[1], texCoords[3], texCoords[5], texVecs[1], axis1, axis2, drop );
	}
	if ( lmapCoords )
	{
		SolveEquations( matrix, factor, permutation, lmapCoords[0], lmapCoords[2], lmapCoords[4], lmapVecs[0], axis1, axis2, drop );
		SolveEquations( matrix, factor, permutation, lmapCoords[1], lmapCoords[3], lmapCoords[5], lmapVecs[1], axis1, axis2, drop );
	}
	if ( colors )
	{
		SolveEquations( matrix, factor, permutation, colors[0], colors[4], colors[8], colorVecs[0], axis1, axis2, drop );
		SolveEquations( matrix, factor, permutation, colors[1], colors[5], colors[9], colorVecs[1], axis1, axis2, drop );
		SolveEquations( matrix, factor, permutation, colors[2], colors[6], colors[10], colorVecs[2], axis1, axis2, drop );
		SolveEquations( matrix, factor, permutation, colors[3], colors[7], colors[11], colorVecs[3], axis1, axis2, drop );
	}
}

static void SelectSurfaceTextureTriangle( const drawVert_t *verts, const vec3_t normal, int numVerts, float dist, vec3_t positions[3], vec2_t texCoords[3], vec2_t lmapCoords[3] )
{
	int		i;
	int		j;
	int		k;
	int		selectedI;
	int		selectedJ;
	int		selectedK;
	float	bestScore;
	float	score;
	vec3_t	edgeA;
	vec3_t	edgeB;
	vec3_t	cross;
	float	offset;

	selectedI = 0;
	selectedJ = 0;
	selectedK = 0;
	bestScore = 0;
	for ( k = 2; k < numVerts; k++ )
	{
		for ( j = 1; j < k; j++ )
		{
			Vec3Sub( verts[k].xyz, verts[j].xyz, edgeA );
			for ( i = 0; i < j; i++ )
			{
				Vec3Sub( verts[i].xyz, verts[j].xyz, edgeB );
				Vec3Cross( edgeB, edgeA, cross );
				score = Vec3Dot( cross, normal );
				if ( score > bestScore )
				{
					bestScore = score;
					selectedI = i;
					selectedJ = j;
					selectedK = k;
				}
			}
		}
	}

	offset = dist - Vec3Dot( normal, verts[selectedI].xyz );
	Vec3Mad( verts[selectedI].xyz, offset, normal, positions[0] );
	Vec3Copy( verts[selectedI].xyz, positions[0] );
	texCoords[0][0] = verts[selectedI].st[0];
	texCoords[0][1] = verts[selectedI].st[1];
	lmapCoords[0][0] = verts[selectedI].lightmap[0];
	lmapCoords[0][1] = verts[selectedI].lightmap[1];
	offset = dist - Vec3Dot( normal, verts[selectedJ].xyz );
	Vec3Mad( verts[selectedJ].xyz, offset, normal, positions[1] );
	Vec3Copy( verts[selectedJ].xyz, positions[1] );
	texCoords[1][0] = verts[selectedJ].st[0];
	texCoords[1][1] = verts[selectedJ].st[1];
	lmapCoords[1][0] = verts[selectedJ].lightmap[0];
	lmapCoords[1][1] = verts[selectedJ].lightmap[1];
	offset = dist - Vec3Dot( normal, verts[selectedK].xyz );
	Vec3Mad( verts[selectedK].xyz, offset, normal, positions[2] );
	Vec3Copy( verts[selectedK].xyz, positions[2] );
	texCoords[2][0] = verts[selectedK].st[0];
	texCoords[2][1] = verts[selectedK].st[1];
	lmapCoords[2][0] = verts[selectedK].lightmap[0];
	lmapCoords[2][1] = verts[selectedK].lightmap[1];
}

static bool WindingsCoplanar( const winding_t *w0, const vec3_t normal0, const vec3_t normal1, float dist0, const winding_t *w1, float dist1 )
{
	int		pointIndex;
	double	normalDot;

	normalDot = normal0[1] * normal1[1] + normal0[2] * normal1[2] + normal0[0] * normal1[0];
	if ( (float)normalDot < 0.999f )
		return false;
	if ( fabs( dist0 - dist1 ) > 0.001f )
		return false;
	for ( pointIndex = 0; pointIndex < w0->numpoints; pointIndex++ )
	{
		const float	*point = w0->p[pointIndex];
		float		value = point[0] * normal1[0];

		value += point[2] * normal1[2];
		value += point[1] * normal1[1];
		if ( value - dist1 > 0.001f )
			return false;
	}
	for ( pointIndex = 0; pointIndex < w1->numpoints; pointIndex++ )
	{
		const float	*point = w1->p[pointIndex];
		float		value = point[0] * normal0[0];

		value += point[2] * normal0[2];
		value += point[1] * normal0[1];
		if ( value - dist0 > 0.001f )
			return false;
	}
	return true;
}

static bool TexVecsEquivalent( const winding_t *w, const float *vecs0, const float *vecs1, int texSize )
{
	int		pointIndex;
	float	value[2];

	for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
	{
		value[0] = Vec3Dot( w->p[pointIndex], vecs0 ) + vecs0[3];
		value[1] = Vec3Dot( w->p[pointIndex], vecs1 ) + vecs1[3];
		value[1] -= value[0];
		if ( fabs( value[1] ) * texSize > 0.001f )
			return false;
	}
	return true;
}

static bool TexVecsEquivalentOnWindings( const winding_t *w0, const winding_t *w1, const float *vecs0, const float *vecs1, int texSize )
{
	return TexVecsEquivalent( w0, vecs0, vecs1, texSize ) && TexVecsEquivalent( w1, vecs0, vecs1, texSize );
}

#line 1705
#line 1729
void CoalesceAllTriSurfs( void )
{
	int		cellCount;
	int		cellIndex;

	cellCount = TrisGetCellListCount();
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
		CoalesceTriSurfs( &triGlob.cellSurfs[cellIndex] );
}

static bool TriSurfsShareGridCell( const triSurf_t *surf0, const triSurf_t *surf1, int axis, float gridSize )
{
	float	scale;

	scale = 1.0f / gridSize;
	if ( FastFloor( ( surf0->mins[axis] + 0.002f ) * scale ) != FastFloor( ( surf1->mins[axis] + 0.002f ) * scale ) )
		return false;
	if ( FastCeil( ( surf0->maxs[axis] - 0.002f ) * scale ) != FastCeil( ( surf1->maxs[axis] - 0.002f ) * scale ) )
		return false;
	return true;
}

bool TriSurfsMergeable( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	float	gridSize;

	if ( !BoundsOverlap( surf0->mins, surf0->maxs, surf1->mins, surf1->maxs ) )
		return false;
	gridSize = surf0->props->gridSize;
	if ( gridSize != 0 )
	{
		if ( !TriSurfsShareGridCell( surf0, surf1, 0, gridSize ) )
			return false;
		if ( !TriSurfsShareGridCell( surf0, surf1, 1, gridSize ) )
			return false;
		if ( !TriSurfsShareGridCell( surf0, surf1, 2, gridSize ) )
			return false;
	}
	return true;
}

void CalcTriCellBounds( void )
{
	int			cellCount;
	int			cellIndex;
	triSurf_t	*surf;
	vec3_t		epsilonVec = { 0.2f, 0.2f, 0.2f };

	cellCount = TrisGetCellListCount();
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
	{
		ClearBounds( triGlob.cellBounds[cellIndex][0], triGlob.cellBounds[cellIndex][1] );
		for ( surf = triGlob.cellSurfs[cellIndex]; surf; surf = surf->visGroupNext )
		{
			if ( surf->props->noDraw )
				continue;
			WindingBounds( surf->verts.w, surf->mins, surf->maxs );
			Vec3Sub( surf->mins, epsilonVec, surf->mins );
			Vec3Add( surf->maxs, epsilonVec, surf->maxs );
			ExpandBounds( surf->mins, surf->maxs, triGlob.cellBounds[cellIndex][0], triGlob.cellBounds[cellIndex][1] );
		}
	}
}

void FixTriTJunctions( void )
{
	int			cellCount;
	vec3_t		mins;
	vec3_t		maxs;
	int			cellIndex;

	cellCount = TrisGetCellListCount();
	ClearBounds( mins, maxs );
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
		ExpandBounds( triGlob.cellBounds[cellIndex][0], triGlob.cellBounds[cellIndex][1], mins, maxs );
	BuildGridTree( mins, maxs );
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
		LinkDrawTriSurfListIntoGridTree( triGlob.cellSurfs[cellIndex] );
	SetTJuncAuxElemSize( 0 );
	SetTJuncEpsilon( 0.15f );
	SetTJuncUseGrid( true );
	FixTJunctionsInBounds( mins, maxs );
	SetTJuncEpsilon( 0.1f );
}

// Triangle surface merging and grid operations.
int SnapWindingToMergedVerts( int firstVertIndex, int pointCount, const int *vertRemap, int *snappedWinding, void *auxData, int auxElemSize );
int *MergeCloseVerts( const float *baseVert, int coordCount, unsigned int vertStride, int vertCount, float epsilon );
void SnapMergedVerts( float *baseVert, unsigned int vertStride, int vertCount, int originalVertCount, const int *vertRemap );
void FreeMergedVerts( int *vertRemap );
void BeginConcaveMerge( int surfLimit, bool (*GroupableCallback)( const triSurf_t *surf0, const triSurf_t *surf1 ), int holeMode );
void EndConcaveMerge( void );
void MergeTriSurfListIntoConcave( triSurf_t **listHead, const vec3_t mins, const vec3_t maxs, tree_t *tree, int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) );
void TetherTriSurfHoles( triSurf_t *surf, bool isSelected );
void AllocGridTree( void );
void FreeGridTree( void );
void SetTJuncBounds( const vec3_t mins, const vec3_t maxs );
bool TriSurfsMatch( const triSurf_t *surf0, const triSurf_t *surf1 );

static void EmitTriSurfVerts( const triSurfProps_t *props, const winding_t *w )
{
	int			pointIndex;
	triVert_t	*vert;

	for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
	{
		vert = &triGlob.verts[triGlob.vertCount++];
		Vec3Copy( w->p[pointIndex], vert->xyz );
		Vec3Copy( w->p[pointIndex], vert->snappedXyz );
		vert->st[0] = Vec3Dot( props->texVecs[0], vert->xyz ) + props->texVecs[0][3];
		vert->st[1] = Vec3Dot( props->texVecs[1], vert->xyz ) + props->texVecs[1][3];
		vert->lmap[0] = Vec3Dot( props->lmapVecs[0], vert->xyz ) + props->lmapVecs[0][3];
		vert->lmap[1] = Vec3Dot( props->lmapVecs[1], vert->xyz ) + props->lmapVecs[1][3];
		vert->lmap[0] = ClampFloat( vert->lmap[0], 0.0f, 1.0f );
		vert->lmap[1] = ClampFloat( vert->lmap[1], 0.0f, 1.0f );
		Vec3Copy( props->plane, vert->normal );
		if ( vert->lmap[0] < 0 )
			vert->lmap[0] = 0;
		else if ( vert->lmap[0] > 1 )
			vert->lmap[0] = 1;
		if ( vert->lmap[1] < 0 )
			vert->lmap[1] = 0;
		else if ( vert->lmap[1] > 1 )
			vert->lmap[1] = 1;
	}
}

void EmitCellTriSurfVerts( void )
{
	int						listCount;
	int						listIndex;
	triSurf_t				*surf;
	const triPropsLink_t	*link;

	listCount = TrisGetCellListCount();
	for ( listIndex = 0; listIndex < listCount; listIndex++ )
	{
		for ( surf = triGlob.cellSurfs[listIndex]; surf; surf = surf->visGroupNext )
		{
			if ( !surf->props->coalesceChain )
			{
				EmitTriSurfVerts( surf->props, surf->verts.w );
				continue;
			}
			for ( link = surf->props->coalesceChain; link; link = link->next )
				EmitTriSurfVerts( link->props, surf->verts.w );
		}
	}
}

static void MergeVertRemapClasses( int *vertRemap, int keepVert, int dropVert )
{
	int		temp;
	int		vertIndex;

	if ( dropVert < keepVert )
	{
		temp = keepVert;
		keepVert = dropVert;
		dropVert = temp;
	}
	for ( vertIndex = dropVert; vertIndex < triGlob.vertCount; vertIndex++ )
	{
		if ( vertRemap[vertIndex] == dropVert )
			vertRemap[vertIndex] = keepVert;
	}
}

static int TriSurfPropsCount( const triSurfProps_t *props )
{
	if ( !props->coalesceChain )
		return 1;
	return CountCoalesceChain( props->coalesceChain );
}

static int *BuildTriVertRemap( void )
{
	return MergeCloseVerts( triGlob.verts[0].xyz, 3, sizeof( triGlob.verts[0] ), triGlob.vertCount, 0.2f );
}

#line 1998
static void MergeCoincidentWindingVerts( int *vertRemap )
{
	int			listCount;
	int			listIndex;
	triSurf_t	*surf;
	int			firstVertIndex;
	int			axis0;
	int			axis1;
	int			propsCount;
	int			pointIndex;
	int			otherIndex;
	vec2_t		delta;
	int			vertOffset;
	int			propsIndex;

	listCount = TrisGetCellListCount();
	firstVertIndex = triGlob.originalVertCount;
	for ( listIndex = 0; listIndex < listCount; listIndex++ )
	{
		for ( surf = triGlob.cellSurfs[listIndex]; surf; surf = surf->visGroupNext )
		{
			Vec3ProjectionCoords( surf->props->plane, &axis0, &axis1 );
			propsCount = TriSurfPropsCount( surf->props );
			assert( propsCount >= 1 );
			for ( pointIndex = 0; pointIndex < surf->verts.w->numpoints; pointIndex++ )
			{
				for ( otherIndex = pointIndex + 1; otherIndex < surf->verts.w->numpoints; otherIndex++ )
				{
					if ( vertRemap[firstVertIndex + pointIndex] == vertRemap[firstVertIndex + otherIndex] )
						continue;
					delta[0] = triGlob.verts[firstVertIndex + pointIndex].xyz[axis0] - triGlob.verts[firstVertIndex + otherIndex].xyz[axis0];
					delta[1] = triGlob.verts[firstVertIndex + pointIndex].xyz[axis1] - triGlob.verts[firstVertIndex + otherIndex].xyz[axis1];
					if ( Vec2LengthSq( delta ) < 0.0000019083022f )
					{
						for ( vertOffset = 0, propsIndex = 0; propsIndex < propsCount; propsIndex++ )
						{
							MergeVertRemapClasses( vertRemap, vertRemap[firstVertIndex + pointIndex + vertOffset], vertRemap[firstVertIndex + otherIndex + vertOffset] );
							vertOffset += surf->verts.w->numpoints;
						}
					}
				}
			}
			firstVertIndex += propsCount * surf->verts.w->numpoints;
		}
	}
	assert( firstVertIndex == triGlob.vertCount );
}

#line 2048
static void SnapTriSurfWindings( const int *vertRemap )
{
	int			listCount;
	int			listIndex;
	int			firstVertIndex;
	triSurf_t	**link;
	triSurf_t	*surf;
	int			snappedWinding[MAX_POINTS_ON_CONCAVE_WINDING];
	int			snappedCount;
	int			pointIndex;
	int			propsCount;

	listCount = TrisGetCellListCount();
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );
	firstVertIndex = triGlob.originalVertCount;
	for ( listIndex = 0; listIndex < listCount; listIndex++ )
	{
		link = &triGlob.cellSurfs[listIndex];
		for ( surf = *link; surf; surf = *link )
		{
#line 2070
			assert( surf->verts.w->numpoints <= ARRAY_COUNT( snappedWinding ) );
			snappedCount = SnapWindingToMergedVerts( firstVertIndex, surf->verts.w->numpoints, vertRemap, snappedWinding, surf->verts.auxData, surf->auxElemSize );

			surf->transient.wOrig = AllocWinding( snappedCount );
			for ( pointIndex = 0; pointIndex < snappedCount; pointIndex++ )
			{
				Vec3Copy( triGlob.verts[snappedWinding[pointIndex]].xyz, surf->verts.w->p[pointIndex] );
				Vec3Copy( triGlob.verts[snappedWinding[pointIndex]].snappedXyz, surf->transient.wOrig->p[pointIndex] );
			}

			propsCount = TriSurfPropsCount( surf->props );
			assert( propsCount >= 1 );

			firstVertIndex += propsCount * surf->verts.w->numpoints;

			if ( snappedCount < 3 )
			{
				*link = surf->visGroupNext;
				FreeTriSurf( surf );
			}
			else
			{
				surf->verts.w->numpoints = snappedCount;
				surf->transient.wOrig->numpoints = snappedCount;
				link = &surf->visGroupNext;
			}
		}
	}

	assert( firstVertIndex == triGlob.vertCount );
}

void TrisEndStep( void )
{
	double	elapsed;

	if ( trisStepStartTime == 0.0 )
		return;
	elapsed = I_FloatTime() - trisStepStartTime;
	if ( elapsed >= 5.0 )
		printf( "finished in %.0lf seconds\n", elapsed );
	trisStepStartTime = 0.0;
}

static void TrisBeginStep( const char *description )
{
	if ( entity_num )
		return;
	TrisEndStep();
	printf( "%s...\n", description );
	trisStepStartTime = I_FloatTime();
}

/*
 * Dead-code reconstruction (not original source)
 * These allocation and release entry points each forward to one grid-tree
 * operation. Their lifecycle brackets triangle winding processing.
 */
static void TrisAllocGridTree( void )
{
	AllocGridTree();
}

static void TrisFreeGridTree( void )
{
	FreeGridTree();
}

#line 2123
static void SmoothVertGroup( const int *sortedVerts, int vertCount )
{
	int			vertIndex;
	int			otherIndex;
	triVert_t	*vert;
	triVert_t	*other;

	for ( vertIndex = 1; vertIndex < vertCount; vertIndex++ )
	{
		vert = &triGlob.verts[sortedVerts[vertIndex]];
		for ( otherIndex = 0; otherIndex < vertIndex; otherIndex++ )
		{
			other = &triGlob.verts[sortedVerts[otherIndex]];
			if ( Vec3Dot( vert->normal, other->normal ) >= max( vert->smoothAngle, other->smoothAngle ) )
			{
				Vec3Add( vert->normal, other->smoothedNormal, other->smoothedNormal );
				Vec3Add( other->normal, vert->smoothedNormal, vert->smoothedNormal );
			}
		}
	}
	for ( vertIndex = 0; vertIndex < vertCount; vertIndex++ )
		Vec3Normalize( triGlob.verts[sortedVerts[vertIndex]].smoothedNormal );
}

static int CompareVertsByIndexMap( const void *elem0, const void *elem1 )
{
	int index[2] = { *(const int *)elem0, *(const int *)elem1 };
	index[0] = triGlob.indexMap[index[0]];
	index[1] = triGlob.indexMap[index[1]];
	return index[0] - index[1];
}

#line 2225
void SmoothTriVertNormals( int *indexMap )
{
	int		vertIndex;
	int		sortedCount;
	int		*sortedVerts;
	int		thisIndexMap;
	int		groupEnd;

	for ( vertIndex = 0; vertIndex < triGlob.vertCount; vertIndex++ )
		Vec3Copy( triGlob.verts[vertIndex].normal, triGlob.verts[vertIndex].smoothedNormal );
	sortedCount = triGlob.vertCount - triGlob.originalVertCount;
	sortedVerts = new int[sortedCount];
	vertIndex = triGlob.originalVertCount;
	if ( triGlob.originalVertCount < triGlob.vertCount )
	{
		do
		{
			sortedVerts[vertIndex - triGlob.originalVertCount] = vertIndex;
			vertIndex++;
		} while ( vertIndex < triGlob.vertCount );
	}
#line 2239
	sanityCheck( triGlob.indexMap == NULL );
	triGlob.indexMap = indexMap;
	qsort( sortedVerts, sortedCount, sizeof( sortedVerts[0] ), CompareVertsByIndexMap );
	triGlob.indexMap = NULL;

	for ( vertIndex = 0; vertIndex < sortedCount; vertIndex = groupEnd )
	{
		thisIndexMap = indexMap[sortedVerts[vertIndex]];
		assert( vertIndex == 0 || thisIndexMap > indexMap[sortedVerts[vertIndex - 1]] );
		for ( groupEnd = vertIndex + 1; groupEnd < sortedCount; groupEnd++ )
		{
			if ( indexMap[sortedVerts[groupEnd]] != thisIndexMap )
				break;
		}
		SmoothVertGroup( &sortedVerts[vertIndex], groupEnd - vertIndex );
	}
	delete[] sortedVerts;
}

// Group triangle records into soups, split at the soup limits, and emit cell AABB trees.

#line 2262
#define	MAX_TRI_SUBGROUPS				0x10000		// Error text "%i > MAX_TRI_SUBGROUPS"
#define	MAX_TRI_GROUP_MERGE_TRIS		32
#define	MAX_SOUP_TRIS					0x5555
#define	MAX_SOUP_VERTS					0x154A
#define	MAX_SOUP_INDICES				0x180
#define	MAX_SOUP_PARTITION_INDICES		0x7FC0
#define	MAX_SOUP_MERGE_VERTS			0x20000
#define	MAX_AABB_TREE_LEAF_SURFACES		16
#define	MAX_AABB_TREE_STACK_ITEMS		0x8000

struct triSoup_t
{
	unsigned short		material;
	unsigned short		lightmapIndex;
	int					firstVert;
	int					vertCount;
	int					indexCount;
	int					firstIndex;
};

struct triGroup_t
{
	int					firstTri;
	int					triCount;
	vec3_t				mins;
	vec3_t				maxs;
	vec3_t				extents;
};

struct sortedTri_t
{
	int					vertIndex[3];
	triRecord_t			*tri;
};

extern "C" unsigned char	cellCullGroupBits[MAX_MAP_CELLS * MAX_MAP_CULLGROUPS / 8];
int ShaderCastsShadow( const shaderInfo_t *si );
void AddShadowCasterTri( int usage, const vec3_t v0, const vec3_t v1, const vec3_t v2 );

#line 2260
static int CompareTrisForSoups( const void *elem0, const void *elem1 )
{
	const triRecord_t	*tri0;
	const triRecord_t	*tri1;
	int					diff;

	tri0 = (const triRecord_t *)elem0;
	tri1 = (const triRecord_t *)elem1;
	diff = tri0->cellIndex - tri1->cellIndex;
	if ( diff )
		return diff;
	diff = tri0->cullGroupIndex - tri1->cullGroupIndex;
	if ( diff )
		return diff;
	diff = (const char *)tri0->si - (const char *)tri1->si;
	if ( diff )
		return diff;
	return tri0->lightmapNum - tri1->lightmapNum;
}

static int CompareTrisByGroupId( const void *elem0, const void *elem1 )
{
	return ((const triRecord_t *)elem0)->triGroupId - ((const triRecord_t *)elem1)->triGroupId;
}

#line 2293
static void SortTriVertIndices( const int *from, int *to )
{
	assert( from );
	assert( to );
	assert( from != to );

	if ( from[0] < from[1] )
	{
		if ( from[0] < from[2] )
		{
			to[0] = from[0];
			if ( from[1] < from[2] )
			{
				to[1] = from[1];
				to[2] = from[2];
			}
			else
			{
				to[1] = from[2];
				to[2] = from[1];
			}
		}
		else
		{
			to[0] = from[2];
			to[1] = from[0];
			to[2] = from[1];
		}
	}
	else
	{
		if ( from[1] < from[2] )
		{
			to[0] = from[1];
			if ( from[0] < from[2] )
			{
				to[1] = from[0];
				to[2] = from[2];
			}
			else
			{
				to[1] = from[2];
				to[2] = from[0];
			}
		}
		else
		{
			to[0] = from[2];
			to[1] = from[1];
			to[2] = from[0];
		}
	}
}

static bool SortedTrisShareEdge( const int *tri0, const int *tri1 )
{
	if ( tri0[2] == tri1[2] )
	{
		if ( tri0[0] == tri1[0] )
			return true;
		if ( tri0[1] == tri1[0] )
			return true;
		if ( tri0[0] == tri1[1] )
			return true;
		if ( tri0[1] == tri1[1] )
			return true;
		return false;
	}
	if ( tri0[2] == tri1[1] )
	{
		if ( tri0[0] == tri1[0] )
			return true;
		if ( tri0[1] == tri1[0] )
			return true;
		return false;
	}
	if ( tri0[1] == tri1[2] )
	{
		if ( tri0[0] == tri1[0] )
			return true;
		if ( tri0[0] == tri1[1] )
			return true;
		return false;
	}
	if ( tri0[1] == tri1[1] )
	{
		if ( tri0[0] == tri1[0] )
			return true;
		return false;
	}
	return false;
}

#line 2376
static int CompareSortedTris( const void *elem0, const void *elem1 )
{
	const sortedTri_t	*tri0;
	const sortedTri_t	*tri1;
	int					diff;

	tri0 = (const sortedTri_t *)elem0;
	tri1 = (const sortedTri_t *)elem1;
	diff = tri0->vertIndex[0] - tri1->vertIndex[0];
	if ( diff )
		return diff;
	diff = tri0->vertIndex[1] - tri1->vertIndex[1];
	if ( diff )
		return diff;
	return tri0->vertIndex[2] - tri1->vertIndex[2];
}

#line 2412
static int LabelAdjacentTris( triRecord_t *tris, int triCount, const int *indexMap )
{
	sortedTri_t	*sorted;
	int			vertIndex[3];
	int			triIndex;
	int			firstIndex;
	int			otherIndex;
	int			replaceIndex;
	int			groupId;
	int			otherGroupId;
	int			nextGroupId;
	int			groupCount;

	sorted = new sortedTri_t[triCount];
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		tris[triIndex].triGroupId = 0;
		vertIndex[0] = indexMap[tris[triIndex].vertIndex[0]];
		vertIndex[1] = indexMap[tris[triIndex].vertIndex[1]];
		vertIndex[2] = indexMap[tris[triIndex].vertIndex[2]];
		SortTriVertIndices( vertIndex, sorted[triIndex].vertIndex );
		sorted[triIndex].tri = &tris[triIndex];
	}
	qsort( sorted, triCount, sizeof( sorted[0] ), CompareSortedTris );

	nextGroupId = 1;
	groupCount = 0;
	firstIndex = 0;
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		while ( sorted[triIndex].vertIndex[1] > sorted[firstIndex].vertIndex[2] )
			firstIndex++;
		groupId = sorted[triIndex].tri->triGroupId;
		for ( otherIndex = firstIndex; otherIndex < triIndex; otherIndex++ )
		{
			if ( sorted[otherIndex].tri->triGroupId == groupId )
				continue;
			if ( !SortedTrisShareEdge( sorted[triIndex].vertIndex, sorted[otherIndex].vertIndex ) )
				continue;
			otherGroupId = sorted[otherIndex].tri->triGroupId;
			if ( groupId )
			{
				for ( replaceIndex = 0; replaceIndex < triIndex; replaceIndex++ )
				{
					if ( sorted[replaceIndex].tri->triGroupId == groupId )
						sorted[replaceIndex].tri->triGroupId = otherGroupId;
				}
				groupCount--;
			}
			sorted[triIndex].tri->triGroupId = otherGroupId;
			groupId = otherGroupId;
		}
		if ( !groupId )
		{
			sorted[triIndex].tri->triGroupId = nextGroupId++;
			groupCount++;
		}
	}
	delete[] sorted;

	assert( groupCount >= 1 );
	if ( groupCount > 1 )
		qsort( tris, triCount, sizeof( tris[0] ), CompareTrisByGroupId );
	return groupCount;
}

#line 2480
static void MergeTriGroups( triRecord_t *tris, int triCount, int firstGroup, int secondGroup, const vec3_t mins, const vec3_t maxs, const vec3_t extents, triGroup_t *group, int groupCount )
{
	int			triIndex;
	int			groupIndex;
	int			movedTriCount;
	int			firstTriEnd;
	triRecord_t	*movedTris;

	assert( tris );
	assert( firstGroup < secondGroup );
	assert( secondGroup < groupCount );
	assert( group[firstGroup].firstTri + group[firstGroup].triCount <= group[secondGroup].firstTri );
	assert( group[secondGroup].firstTri + group[secondGroup].triCount <= triCount );
	assert( mins );
	assert( maxs );

	for ( triIndex = group[secondGroup].firstTri; triIndex < group[secondGroup].firstTri + group[secondGroup].triCount; triIndex++ )
	{
		sanityCheck( tris[triIndex].triGroupId == secondGroup );
		tris[triIndex].triGroupId = firstGroup;
	}
	for ( ; triIndex < triCount; triIndex++ )
	{
		sanityCheck( tris[triIndex].triGroupId > secondGroup );
		tris[triIndex].triGroupId--;
	}

	movedTriCount = group[secondGroup].triCount;
	if ( secondGroup - firstGroup > 1 )
	{
		firstTriEnd = group[firstGroup].firstTri + group[firstGroup].triCount;
		movedTris = new triRecord_t[movedTriCount];
		memcpy( movedTris, &tris[group[secondGroup].firstTri], sizeof( triRecord_t ) * movedTriCount );
		memmove( &tris[firstTriEnd + movedTriCount], &tris[firstTriEnd], sizeof( triRecord_t ) * ( group[secondGroup].firstTri - firstTriEnd ) );
		memcpy( &tris[firstTriEnd], movedTris, sizeof( triRecord_t ) * movedTriCount );
		delete[] movedTris;
		for ( groupIndex = firstGroup + 1; groupIndex < secondGroup; groupIndex++ )
			group[groupIndex].firstTri += movedTriCount;
	}
	for ( groupIndex = secondGroup; groupIndex + 1 < groupCount; groupIndex++ )
		group[groupIndex] = group[groupIndex + 1];
	group[firstGroup].triCount += movedTriCount;
	Vec3Copy( mins, group[firstGroup].mins );
	Vec3Copy( maxs, group[firstGroup].maxs );
	Vec3Copy( extents, group[firstGroup].extents );
}

#line 2532
static int MergeNearbyTriGroups( triRecord_t *tris, int triCount, int groupCount )
{
	triGroup_t	group[MAX_TRI_SUBGROUPS];
	int			groupId;
	int			triIndex;
	int			endTri;
	int			firstGroup;
	int			secondGroup;
	int			axis;
	int			prevGroupCount;
	vec3_t		mins;
	vec3_t		maxs;
	vec3_t		extents;

	if ( groupCount > MAX_TRI_SUBGROUPS )
		Error( "%i > MAX_TRI_SUBGROUPS", groupCount );

	groupId = 0;
	for ( triIndex = 0; triIndex < triCount; triIndex = endTri )
	{
		ClearBounds( group[groupId].mins, group[groupId].maxs );
		group[groupId].firstTri = triIndex;
		for ( endTri = triIndex + 1; endTri < triCount; endTri++ )
		{
			if ( tris[endTri].triGroupId != tris[triIndex].triGroupId )
				break;
			tris[endTri].triGroupId = groupId;
			AddPointToBounds( triGlob.verts[tris[endTri].vertIndex[0]].xyz, group[groupId].mins, group[groupId].maxs );
			AddPointToBounds( triGlob.verts[tris[endTri].vertIndex[1]].xyz, group[groupId].mins, group[groupId].maxs );
			AddPointToBounds( triGlob.verts[tris[endTri].vertIndex[2]].xyz, group[groupId].mins, group[groupId].maxs );
		}
		tris[triIndex].triGroupId = groupId;
		AddPointToBounds( triGlob.verts[tris[triIndex].vertIndex[0]].xyz, group[groupId].mins, group[groupId].maxs );
		AddPointToBounds( triGlob.verts[tris[triIndex].vertIndex[1]].xyz, group[groupId].mins, group[groupId].maxs );
		AddPointToBounds( triGlob.verts[tris[triIndex].vertIndex[2]].xyz, group[groupId].mins, group[groupId].maxs );
		Vec3Sub( group[groupId].maxs, group[groupId].mins, group[groupId].extents );
		group[groupId].triCount = endTri - triIndex;
		groupId++;
	}
	assert( groupId == groupCount );

	do
	{
		prevGroupCount = groupCount;
		for ( firstGroup = groupCount - 2; firstGroup >= 0; firstGroup-- )
		{
			for ( secondGroup = firstGroup + 1; secondGroup < groupCount; secondGroup++ )
			{
				if ( group[secondGroup].triCount + group[firstGroup].triCount > MAX_TRI_GROUP_MERGE_TRIS )
					continue;
				for ( axis = 0; axis < 3; axis++ )
				{
					mins[axis] = min( group[secondGroup].mins[axis], group[firstGroup].mins[axis] );
					maxs[axis] = max( group[secondGroup].maxs[axis], group[firstGroup].maxs[axis] );
					extents[axis] = maxs[axis] - mins[axis];
					if ( extents[axis] > group[secondGroup].extents[axis] + group[firstGroup].extents[axis] + 128.0f )
						break;
				}
				if ( axis < 3 )
					continue;
				MergeTriGroups( tris, triCount, firstGroup, secondGroup, mins, maxs, extents, group, groupCount );
				groupCount--;
				secondGroup = firstGroup;
			}
		}
	} while ( groupCount != prevGroupCount );
	return groupCount;
}

static int ClusterTriRecords( triRecord_t *tris, int triCount, const int *indexMap )
{
	int		groupCount;

	groupCount = LabelAdjacentTris( tris, triCount, indexMap );
	if ( groupCount > 1 )
		groupCount = MergeNearbyTriGroups( tris, triCount, groupCount );
	return groupCount;
}

static void FilterTriWindingIntoCells( winding_t *w, const vec4_t plane, const triRecord_t *tri, node_t *node )
{
	plane_t		*split;
	winding_t	*front;
	winding_t	*back;
	int			bit;
	float		dot;

	if ( !w )
		return;
	if ( node->cellnum != CELLNUM_UNKNOWN )
	{
		if ( node->cellnum >= 0 )
		{
			bit = ( node->cellnum << 11 ) + tri->cullGroupIndex;
			cellCullGroupBits[bit >> 3] |= 1 << ( bit & 7 );
		}
		FreeWinding( w );
		return;
	}
	split = &mapplanes[node->planenum];
	dot = split->normal[2] * plane[2] + split->normal[1] * plane[1] + split->normal[0] * plane[0];
	if ( dot > 0.999f && fabs( plane[3] - split->dist ) < 0.001f )
	{
		FilterTriWindingIntoCells( w, plane, tri, node->children[0] );
		return;
	}
	if ( dot < -0.999f && fabs( split->dist + plane[3] ) < 0.001f )
	{
		FilterTriWindingIntoCells( w, plane, tri, node->children[1] );
		return;
	}
	ClipWindingEpsilon( w, split->normal, split->dist, 0.1f, &front, &back, qfalse );
	FilterTriWindingIntoCells( front, plane, tri, node->children[0] );
	FilterTriWindingIntoCells( back, plane, tri, node->children[1] );
	FreeWinding( w );
}

static void TriVertToDrawVert( dvertex_t *out, const triVert_t *in )
{
	Vec3Copy( in->xyz, out->xyz );
	Vec3Copy( in->smoothedNormal, out->normal );
	out->st[0] = in->st[0];
	out->st[1] = in->st[1];
	out->lightmap[0] = in->lmap[0];
	out->lightmap[1] = in->lmap[1];
	Byte4Copy( in->color, out->color );
}

static bool DrawVertsEquivalent( const dvertex_t *compare, const dvertex_t *current, const triRecord_t *compareTri, const triRecord_t *currentTri, int lightmapNum )
{
	float	delta[2];

	if ( !Vec3CompareEpsilon( compare->xyz, current->xyz ) )
		return false;
	if ( Vec3Dot( compare->normal, current->normal ) < 0.999f )
		return false;
	delta[0] = compare->st[0] - current->st[0];
	delta[1] = compare->st[1] - current->st[1];
	delta[0] *= compareTri->si->width;
	delta[1] *= compareTri->si->height;
	if ( delta[1] * delta[1] + delta[0] * delta[0] > 0.25f )
		return false;
	if ( lightmapNum != LIGHTMAP_NONE )
	{
		delta[0] = compare->lightmap[0] - current->lightmap[0];
		delta[1] = compare->lightmap[1] - current->lightmap[1];
		delta[0] *= 512.0f;
		delta[1] *= 512.0f;
		if ( delta[1] * delta[1] + delta[0] * delta[0] > 0.25f )
			return false;
	}
	if ( compare->color[0] != current->color[0]
		|| compare->color[1] != current->color[1]
		|| compare->color[2] != current->color[2]
		|| compare->color[3] != current->color[3] )
		return false;
	if ( compareTri != currentTri
		&& ( Vec3Dot( compareTri->texVecs[0], currentTri->texVecs[0] ) <= 0.0f
		|| Vec3Dot( compareTri->texVecs[1], currentTri->texVecs[1] ) <= 0.0f ) )
	{
		triGlob.unmergeableVertCount++;
		return false;
	}
	return true;
}

static int AddSoupVert( triSoup_t *soup, shaderInfo_t *si, const triVert_t *vert )
{
	dvertex_t	drawVert;

	TriVertToDrawVert( &drawVert, vert );
	if ( numDrawVerts == MAX_MAP_DRAW_VERTS )
		Error( "MAX_MAP_DRAW_VERTS (%i) exceeded\n", MAX_MAP_DRAW_VERTS );
	soup->vertCount++;
	memcpy( &bspVertices[soup->firstVert + soup->vertCount - 1], &drawVert, sizeof( drawVert ) );
	return soup->vertCount - 1;
}

static bool MatchVertWithUVOffset( const shaderInfo_t *si, const dvertex_t *vertA, const dvertex_t *vertB, int *uOffset, int lightmapNum, int *vOffset )
{
	float	delta[2];

	if ( !Vec3CompareEpsilon( vertA->xyz, vertB->xyz ) )
		return false;
	if ( Vec3Dot( vertA->normal, vertB->normal ) < 0.999f )
		return false;
	if ( lightmapNum != LIGHTMAP_NONE )
	{
		delta[0] = vertB->lightmap[0] - vertA->lightmap[0];
		delta[1] = vertB->lightmap[1] - vertA->lightmap[1];
		delta[0] *= 512.0f;
		delta[1] *= 512.0f;
		if ( delta[1] * delta[1] + delta[0] * delta[0] > 0.25f )
			return false;
	}
	if ( vertA->color[0] != vertB->color[0]
		|| vertA->color[1] != vertB->color[1]
		|| vertA->color[2] != vertB->color[2]
		|| vertA->color[3] != vertB->color[3] )
		return false;
	*uOffset = FastRound( vertB->st[0] - vertA->st[0] );
	*vOffset = FastRound( vertB->st[1] - vertA->st[1] );
	delta[0] = vertB->st[0] - vertA->st[0];
	delta[1] = vertB->st[1] - vertA->st[1];
	delta[0] -= *uOffset;
	delta[1] -= *vOffset;
	delta[0] *= si->width;
	delta[1] *= si->height;
	if ( delta[1] * delta[1] + delta[0] * delta[0] > 0.25f )
		return false;
	return true;
}

static bool CheckTriangleUVCompatibility( const unsigned short *indices, int neighborTri, const dvertex_t *verts, const shaderInfo_t *si, int lightmapNum, int tri, int *uOffset, int *vOffset )
{
	int				i;
	int				j;
	int				u;
	int				v;
	bool			found;
	const dvertex_t	*current;
	const dvertex_t	*neighbor;

	found = false;
	for ( i = 0; i < 3; i++ )
	{
		current = &verts[indices[tri + i]];
		for ( j = 0; j < 3; j++ )
		{
			neighbor = &verts[indices[neighborTri + j]];
			if ( current->xyz[0] != neighbor->xyz[0] || current->xyz[1] != neighbor->xyz[1] || current->xyz[2] != neighbor->xyz[2] )
				continue;
			if ( !MatchVertWithUVOffset( si, current, neighbor, &u, lightmapNum, &v ) )
				return false;
			if ( found )
			{
				if ( *uOffset != u || *vOffset != v )
					return false;
			}
			else
			{
				*uOffset = u;
				*vOffset = v;
				found = true;
			}
		}
	}
	return true;
}

static void BuildTriangleNeighbors( const dvertex_t *verts, const unsigned short *indices, int vertCount, int indexCount, int *neighbors )
{
	int		tri;
	int		earlier;
	int		i;
	int		j;
	int		prevI;
	int		prevJ;

	memset( neighbors, -1, sizeof( neighbors[0] ) * indexCount );
	for ( tri = 3; tri < indexCount; tri += 3 )
	{
		for ( earlier = 0; earlier < tri; earlier += 3 )
		{
			for ( prevI = 2, i = 0; i < 3; prevI = i, i++ )
			{
				for ( j = 0, prevJ = 2; j < 3; prevJ = j, j++ )
				{
					if ( Vec3Compare( verts[indices[tri + prevI]].xyz, verts[indices[earlier + j]].xyz )
						&& Vec3Compare( verts[indices[tri + i]].xyz, verts[indices[earlier + prevJ]].xyz ) )
					{
						neighbors[tri + prevI] = earlier;
						neighbors[earlier + prevJ] = tri;
						goto nextPair;
					}
				}
			}
nextPair:
			;
		}
	}
}

#line 2846
static void AdjustTriangleUVs_r( dvertex_t *verts, const unsigned short *indices, const shaderInfo_t *si, int lightmapNum, const int *neighbors, int i, bool *visited )
{
	int		edge;
	int		other;
	int		u;
	int		v;

	assert( i % 3 == 0 );
	visited[i] = true;
	for ( edge = 0; edge < 3; edge++ )
	{
		other = neighbors[i + edge];
		if ( other < 0 || visited[other] )
			continue;
		if ( !CheckTriangleUVCompatibility( indices, other, verts, si, lightmapNum, i, &u, &v ) )
			continue;
		verts[indices[other]].st[0] -= u;
		verts[indices[other]].st[1] -= v;
		verts[indices[other + 1]].st[0] -= u;
		verts[indices[other + 1]].st[1] -= v;
		verts[indices[other + 2]].st[0] -= u;
		verts[indices[other + 2]].st[1] -= v;
		AdjustTriangleUVs_r( verts, indices, si, lightmapNum, neighbors, other, visited );
	}
}

static void AlignNeighborUVs( dvertex_t *verts, int vertCount, const unsigned short *indices, int indexCount, const shaderInfo_t *si, int lightmapNum )
{
	int		*neighbors;
	bool	*visited;
	int		i;

	neighbors = new int[indexCount];
	visited = new bool[indexCount];
	BuildTriangleNeighbors( verts, indices, vertCount, indexCount, neighbors );
	memset( visited, 0, indexCount );
	for ( i = 0; i < indexCount; i += 3 )
	{
		if ( !visited[i] )
			AdjustTriangleUVs_r( verts, indices, si, lightmapNum, neighbors, i, visited );
	}
	delete[] visited;
	delete[] neighbors;
}

static void RecenterTexCoords( dvertex_t *verts, int vertCount )
{
	vec2_t	mins;
	vec2_t	maxs;
	int		i;

	mins[0] = maxs[0] = verts[0].st[0];
	mins[1] = maxs[1] = verts[0].st[1];
	for ( i = 1; i < vertCount; i++ )
	{
		if ( mins[0] > verts[i].st[0] )
			mins[0] = verts[i].st[0];
		else if ( maxs[0] < verts[i].st[0] )
			maxs[0] = verts[i].st[0];
		if ( mins[1] > verts[i].st[1] )
			mins[1] = verts[i].st[1];
		else if ( maxs[1] < verts[i].st[1] )
			maxs[1] = verts[i].st[1];
	}
	mins[0] = FastFloor( ( mins[0] + maxs[0] ) * 0.5f );
	mins[1] = FastFloor( ( mins[1] + maxs[1] ) * 0.5f );
	for ( i = 0; i < vertCount; i++ )
	{
		verts[i].st[0] -= mins[0];
		verts[i].st[1] -= mins[1];
	}
}

static int MergeDuplicateVerts( dvertex_t *verts, int vertCount, unsigned short *indices, int indexCount, const triRecord_t *tris, int lightmapNum )
{
	int				vertTri[MAX_SOUP_MERGE_VERTS];
	unsigned short	vertIndex;
	unsigned short	otherIndex;
	unsigned short	triIndex;
	int				index;

	if ( (unsigned)vertCount > MAX_SOUP_MERGE_VERTS )
		Error( "MergeDuplicateVerts: %i vertices > %i\n", vertCount, MAX_SOUP_MERGE_VERTS );
	for ( vertIndex = 0, triIndex = 0; vertIndex < vertCount; vertIndex += 3, triIndex++ )
	{
		vertTri[vertIndex + 0] = triIndex;
		vertTri[vertIndex + 1] = triIndex;
		vertTri[vertIndex + 2] = triIndex;
	}
	for ( vertIndex = 1; vertIndex < vertCount; )
	{
		for ( otherIndex = 0; otherIndex < vertIndex; otherIndex++ )
		{
			if ( DrawVertsEquivalent( &verts[otherIndex], &verts[vertIndex], &tris[vertTri[otherIndex]], &tris[vertTri[vertIndex]], lightmapNum ) )
				goto merge;
		}
		vertIndex++;
		continue;
merge:
		vertCount--;
		verts[vertIndex] = verts[vertCount];
		vertTri[vertIndex] = vertTri[vertCount];
		for ( index = 0; index < indexCount; index++ )
		{
			if ( indices[index] == vertIndex )
				indices[index] = otherIndex;
			else if ( indices[index] == vertCount )
				indices[index] = vertIndex;
		}
	}
	return vertCount;
}

static int PrepareTriSoupVertices( dvertex_t *verts, int vertCount, unsigned short *indices, int indexCount, const triRecord_t *tris, int lightmapNum )
{
	if ( !tris->si->centerTexCoords )
	{
		AlignNeighborUVs( verts, vertCount, indices, indexCount, tris->si, lightmapNum );
		RecenterTexCoords( verts, vertCount );
	}
	return MergeDuplicateVerts( verts, vertCount, indices, indexCount, tris, lightmapNum );
}

static bool TrianglesShareEdge( const triSoup_t *soup, int tri0, int tri1 )
{
	const unsigned short	*indices;
	const dvertex_t			*verts;
	int						i;
	int						j;
	int						prevI;
	int						prevJ;

	indices = &drawIndexes[soup->firstIndex];
	verts = &bspVertices[soup->firstVert];
	for ( i = 0, prevI = 2; i < 3; prevI = i++ )
	{
		for ( j = 0, prevJ = 2; j < 3; prevJ = j++ )
		{
			if ( Vec3Compare( verts[indices[tri0 + prevI]].xyz, verts[indices[tri1 + j]].xyz )
				&& Vec3Compare( verts[indices[tri0 + i]].xyz, verts[indices[tri1 + prevJ]].xyz ) )
				return true;
		}
	}
	return false;
}

static void ReplaceTriGroupId( short *groupIds, int count, short oldId, short newId )
{
	int		index;

	for ( index = 0; index < count; index++ )
	{
		if ( groupIds[index] == oldId )
			groupIds[index] = newId;
	}
}

static int LabelSoupTriGroups( const triSoup_t *soup, short *groupIds )
{
	int		triIndex;
	int		otherIndex;
	int		nextGroupId;
	int		groupCount;

	nextGroupId = 1;
	groupCount = 0;
	for ( triIndex = 0; triIndex < soup->indexCount / 3; triIndex++ )
	{
		groupIds[triIndex] = 0;
		for ( otherIndex = 0; otherIndex < triIndex; otherIndex++ )
		{
			if ( groupIds[triIndex] != groupIds[otherIndex] && TrianglesShareEdge( soup, triIndex * 3, otherIndex * 3 ) )
			{
				if ( groupIds[triIndex] )
				{
					ReplaceTriGroupId( groupIds, triIndex, groupIds[triIndex], groupIds[otherIndex] );
					groupCount--;
				}
				groupIds[triIndex] = groupIds[otherIndex];
			}
		}
		if ( !groupIds[triIndex] )
		{
			groupIds[triIndex] = nextGroupId++;
			groupCount++;
		}
	}
	return groupCount;
}

static void PartitionSoup_r( triSoup_t *soup, bool tryGroupSplit );

#line 3068
static bool SplitSoupByGroups( const triSoup_t *soup )
{
	short			*groupIds;
	int				groupCount;
	dvertex_t		*verts;
	unsigned short	*indexes;
	unsigned short	*indexMap;
	int				indexCount;
	int				groupId;
	int				triIndex;
	int				corner;
	int				vertIndex;
	triSoup_t		subSoup;

	groupIds = new short[soup->indexCount / 3];
	groupCount = LabelSoupTriGroups( soup, groupIds );
	assert( groupCount >= 1 );
	if ( groupCount == 1 )
	{
		delete[] groupIds;
		return false;
	}

	verts = new dvertex_t[soup->vertCount];
	memcpy( verts, &bspVertices[soup->firstVert], sizeof( dvertex_t ) * soup->vertCount );
	indexes = new unsigned short[soup->indexCount];
	memcpy( indexes, &drawIndexes[soup->firstIndex], sizeof( unsigned short ) * soup->indexCount );
	indexMap = new unsigned short[soup->indexCount];
	indexCount = soup->indexCount;

	groupId = 0;
	for ( ; groupCount; groupCount-- )
	{
		subSoup.material = soup->material;
		subSoup.lightmapIndex = soup->lightmapIndex;
		subSoup.firstIndex = numDrawIndexes;
		subSoup.indexCount = 0;
		subSoup.firstVert = numDrawVerts;
		subSoup.vertCount = 0;
		memset( indexMap, -1, sizeof( unsigned short ) * indexCount );
		while ( !subSoup.indexCount )
		{
			groupId++;
			for ( triIndex = 0; triIndex < indexCount / 3; triIndex++ )
			{
				if ( groupIds[triIndex] != groupId )
					continue;
				for ( corner = 0; corner < 3; corner++ )
				{
					vertIndex = indexes[triIndex * 3 + corner];
#line 3121
					if ( indexMap[vertIndex] >= subSoup.indexCount )
					{
						bspVertices[subSoup.firstVert + subSoup.vertCount] = verts[vertIndex];
						indexMap[vertIndex] = subSoup.vertCount;
						assertWithInt( indexMap[vertIndex] == subSoup.vertCount, subSoup.vertCount );
						subSoup.vertCount++;
					}
					drawIndexes[subSoup.firstIndex + subSoup.indexCount++] = indexMap[vertIndex];
				}
			}
		}
		PartitionSoup_r( &subSoup, false );
	}

	delete[] indexMap;
	delete[] indexes;
	delete[] verts;
	delete[] groupIds;
	return true;
}

#line 3147
static void ClassifyTriVertsByAxis( const triSoup_t *soup, int axis, float splitValue, byte *isLess, byte *isGreater )
{
	int				triIndex;
	int				corner;
	int				vertIndex;
	int				triCount[2];
	byte			less;
	byte			greater;
	const dvertex_t	*vert;

	memset( isLess, 0, soup->vertCount );
	memset( isGreater, 0, soup->vertCount );
	triCount[0] = 0;
	triCount[1] = 0;
	for ( triIndex = 0; triIndex < soup->indexCount; triIndex += 3 )
	{
		less = false;
		greater = false;
		for ( corner = 0; corner < 3; corner++ )
		{
			vertIndex = drawIndexes[soup->firstIndex + triIndex + corner];
			assertWithInt( vertIndex >= 0 && vertIndex < soup->vertCount, vertIndex );
			vert = &bspVertices[soup->firstVert + vertIndex];
			if ( vert->xyz[axis] < splitValue - 0.001f )
				less = true;
			else if ( vert->xyz[axis] > splitValue + 0.001f )
				greater = true;
		}
		if ( !less && !greater )
		{
			if ( triCount[0] < triCount[1] )
			{
				less = true;
				greater = false;
			}
			else
			{
				less = false;
				greater = true;
			}
		}
		triCount[0] += less;
		triCount[1] += greater;
		for ( corner = 0; corner < 3; corner++ )
		{
			isLess[drawIndexes[soup->firstIndex + triIndex + corner]] |= less;
			isGreater[drawIndexes[soup->firstIndex + triIndex + corner]] |= greater;
		}
	}
}

static unsigned short MapSplitVert( int side, unsigned short vertIndex, int *vertCount, unsigned short **remap, const dvertex_t *verts, dvertex_t **vertexBuffers )
{
	if ( remap[side][vertIndex] >= vertCount[side] )
	{
		remap[side][vertIndex] = vertCount[side];
		vertexBuffers[side][vertCount[side]] = verts[vertIndex];
		vertCount[side]++;
	}
	return remap[side][vertIndex];
}

#line 3216
static void SplitTrisByClassification( int *vertCount, const triSoup_t *soup, const byte *isLess, const byte *isGreater, unsigned short **remap, unsigned short **indexBuffers, int *indexCount, dvertex_t **vertexBuffers )
{
	const dvertex_t	*verts;
	int				triIndex;
	int				corner;
	bool			areAllLess;
	bool			areAllGreater;
	unsigned short	vertIndex;

	verts = &bspVertices[soup->firstVert];
	if ( !vertexBuffers )
	{
		vertCount[0] = soup->vertCount;
		vertCount[1] = soup->vertCount;
	}
	indexCount[0] = 0;
	indexCount[1] = 0;
	for ( triIndex = 0; triIndex < soup->indexCount; triIndex += 3 )
	{
		areAllLess = true;
		areAllGreater = true;
		for ( corner = 0; corner < 3; corner++ )
		{
			vertIndex = drawIndexes[soup->firstIndex + triIndex + corner];
			if ( !isLess[vertIndex] )
				areAllLess = false;
			if ( !isGreater[vertIndex] )
				areAllGreater = false;
		}
		assert( areAllLess || areAllGreater );
		if ( areAllLess && areAllGreater && indexCount[0] < indexCount[1] )
			areAllGreater = false;
		for ( corner = 0; corner < 3; corner++ )
		{
			vertIndex = drawIndexes[soup->firstIndex + triIndex + corner];
			if ( vertexBuffers )
				vertIndex = MapSplitVert( areAllGreater, vertIndex, vertCount, remap, verts, vertexBuffers );
			indexBuffers[areAllGreater][indexCount[areAllGreater]] = vertIndex;
			indexCount[areAllGreater]++;
		}
	}
}

#line 3260
static bool SplitSoupOnAxis( triSoup_t *soup, int axis, float splitValue )
{
	dvertex_t		*vertexBuffers[2];
	unsigned short	*indexBuffers[2];
	unsigned short	*remap[2];
	byte			*isLess;
	byte			*isGreater;
	int				vertCount[2];
	int				indexCount[2];
	int				side;
	bool			splitVerts;
	bool			result;
	triSoup_t		subSoup;

	memset( indexCount, 0, sizeof( indexCount ) );
	memset( vertCount, 0, sizeof( vertCount ) );
	for ( side = 0; side < 2; side++ )
	{
		vertexBuffers[side] = new dvertex_t[soup->vertCount];
		indexBuffers[side] = new unsigned short[soup->indexCount];
		remap[side] = new unsigned short[soup->vertCount];
	}
	isLess = new byte[soup->vertCount];
	isGreater = new byte[soup->vertCount];
	ClassifyTriVertsByAxis( soup, axis, splitValue, isLess, isGreater );
	memset( remap[0], -1, sizeof( unsigned short ) * soup->vertCount );
	memset( remap[1], -1, sizeof( unsigned short ) * soup->vertCount );
	vertCount[0] = 0;
	vertCount[1] = 0;
	splitVerts = soup->vertCount > MAX_SOUP_VERTS;
	SplitTrisByClassification( vertCount, soup, isLess, isGreater, remap, indexBuffers, indexCount, splitVerts ? vertexBuffers : NULL );

	result = indexCount[0] && indexCount[1];
	if ( result )
	{

#line 3301
		assert( vertCount[0] );
		assert( vertCount[1] );
		assert( vertCount[0] + vertCount[1] >= soup->vertCount );

		subSoup.material = soup->material;
		subSoup.lightmapIndex = soup->lightmapIndex;
		for ( side = 0; side < 2; side++ )
		{
			if ( splitVerts )
			{
				subSoup.firstVert = numDrawVerts;
				subSoup.vertCount = vertCount[side];
				memcpy( &bspVertices[subSoup.firstVert], vertexBuffers[side], sizeof( dvertex_t ) * subSoup.vertCount );
			}
			else
			{
				subSoup.firstVert = soup->firstVert;
				subSoup.vertCount = soup->vertCount;
			}
			subSoup.firstIndex = numDrawIndexes;
			subSoup.indexCount = indexCount[side];
			memcpy( &drawIndexes[subSoup.firstIndex], indexBuffers[side], sizeof( unsigned short ) * subSoup.indexCount );
			PartitionSoup_r( &subSoup, false );
			sanityCheck( numDrawVerts >= subSoup.firstVert + subSoup.vertCount );
			sanityCheck( numDrawIndexes == subSoup.firstIndex + subSoup.indexCount );
		}
	}

	delete[] isGreater;
	delete[] isLess;
	for ( side = 1; side >= 0; side-- )
	{
		delete[] remap[side];
		delete[] indexBuffers[side];
		delete[] vertexBuffers[side];
	}
	return result;
}

#line 3342
static void EmitSoup( const triSoup_t *soup )
{
	dtriangleSoup_t	*tris;

	assert( soup->vertCount );
	assert( soup->indexCount );

	if ( numTriangleSurfaces == MAX_MAP_TRIANGLE_SURFS )
		Error( "MAX_MAP_TRIANGLE_SURFS" );
	if ( numDrawIndexes + soup->indexCount > MAX_MAP_DRAW_INDICES )
		Error( "MAX_MAP_DRAW_INDICES" );

	tris = &diskTriSoups[numTriangleSurfaces];
	numTriangleSurfaces++;
	tris->materialIndex = soup->material;
	tris->lightmapIndex = soup->lightmapIndex;
	tris->firstVertex = soup->firstVert;
	tris->vertexCount = soup->vertCount;
	tris->indexCount = soup->indexCount;
	assertWithInt( tris->vertexCount == soup->vertCount, soup->vertCount );
	assertWithInt( tris->indexCount == soup->indexCount, soup->indexCount );
	tris->firstIndex = soup->firstIndex;

	assert( tris->vertexCount == soup->vertCount );
	assert( tris->indexCount == soup->indexCount );

	numDrawIndexes += tris->indexCount;
	sanityCheck( numDrawVerts == tris->firstVertex || numDrawVerts == tris->firstVertex + tris->vertexCount );
	numDrawVerts = tris->firstVertex + tris->vertexCount;
	if ( numDrawVerts > MAX_MAP_DRAW_VERTS )
		Error( "MAX_MAP_DRAW_VERTS (%i) exceeded\n", MAX_MAP_DRAW_VERTS );
}

static void PartitionSoup_r( triSoup_t *soup, bool tryGroupSplit )
{
	vec3_t	mins;
	vec3_t	maxs;
	vec3_t	extents;
	int		index;
	int		axis;
	int		second;
	int		third;

	if ( soup->vertCount <= MAX_SOUP_VERTS && soup->indexCount <= MAX_SOUP_INDICES )
	{
		EmitSoup( soup );
		return;
	}
	if ( tryGroupSplit && SplitSoupByGroups( soup ) )
		return;
	ClearBounds( mins, maxs );
	for ( index = 0; index < soup->indexCount; index++ )
		AddPointToBounds( bspVertices[soup->firstVert + drawIndexes[soup->firstIndex + index]].xyz, mins, maxs );
	Vec3Sub( maxs, mins, extents );
	axis = 0;
	if ( extents[0] < extents[1] )
		axis = 1;
	if ( extents[axis] < extents[2] )
		axis = 2;
	if ( SplitSoupOnAxis( soup, axis, ( mins[axis] + maxs[axis] ) * 0.5f ) )
		return;
	second = ~axis & 1;
	third = ~axis & 2;
	if ( extents[second] < extents[third] )
	{
		second ^= third;
		third ^= second;
		second ^= third;
	}
	if ( SplitSoupOnAxis( soup, second, ( mins[second] + maxs[second] ) * 0.5f ) )
		return;
	if ( SplitSoupOnAxis( soup, third, ( mins[third] + maxs[third] ) * 0.5f ) )
		return;
	if ( soup->vertCount > MAX_SOUP_VERTS || soup->indexCount > MAX_SOUP_PARTITION_INDICES )
		Error( "couldn't partition large draw surface on any axis" );
	EmitSoup( soup );
}

#line 3440
static void EmitSoupFromRecords( triRecord_t *tris, int triCount, tree_t *tree )
{
	TangentSpaceSources	sources;
	triSoup_t			soup;
	int					triIndex;
	int					endTri;
	winding_t			*w;
	vec4_t				plane;

	sources.xyzStride = sizeof( dvertex_t );
	sources.normalStride = sizeof( dvertex_t );
	sources.stStride = sizeof( dvertex_t );
	sources.tangentStride = sizeof( dvertex_t );
	sources.binormalStride = sizeof( dvertex_t );
	for ( triIndex = 0; triIndex < triCount; triIndex = endTri )
	{
		const triRecord_t *firstTri = &tris[triIndex];
		soup.material = EmitShader( firstTri->si->shader, firstTri->si->contents );
		soup.lightmapIndex = firstTri->lightmapNum;
		soup.firstVert = numDrawVerts;
		soup.vertCount = 0;
		soup.firstIndex = numDrawIndexes;
		soup.indexCount = 0;
		for ( endTri = triIndex; endTri < triCount; endTri++ )
		{
			if ( tris[endTri].triGroupId != firstTri->triGroupId )
				break;
			drawIndexes[soup.firstIndex + soup.indexCount++] = AddSoupVert( &soup, tris[endTri].si, &triGlob.verts[tris[endTri].vertIndex[0]] );
			drawIndexes[soup.firstIndex + soup.indexCount++] = AddSoupVert( &soup, tris[endTri].si, &triGlob.verts[tris[endTri].vertIndex[1]] );
			drawIndexes[soup.firstIndex + soup.indexCount++] = AddSoupVert( &soup, tris[endTri].si, &triGlob.verts[tris[endTri].vertIndex[2]] );
			if ( !entity_num && firstTri->cullGroupIndex >= 0 )
			{
				w = AllocWinding( 3 );
				w->numpoints = 3;
				Vec3Copy( triGlob.verts[tris[endTri].vertIndex[0]].xyz, w->p[0] );
				Vec3Copy( triGlob.verts[tris[endTri].vertIndex[1]].xyz, w->p[1] );
				Vec3Copy( triGlob.verts[tris[endTri].vertIndex[2]].xyz, w->p[2] );
				AddPointToBounds( w->p[0], cullGroups[firstTri->cullGroupIndex].mins, cullGroups[firstTri->cullGroupIndex].maxs );
				AddPointToBounds( w->p[1], cullGroups[firstTri->cullGroupIndex].mins, cullGroups[firstTri->cullGroupIndex].maxs );
				AddPointToBounds( w->p[2], cullGroups[firstTri->cullGroupIndex].mins, cullGroups[firstTri->cullGroupIndex].maxs );
				PlaneFromPoints( plane, w->p[0], w->p[1], w->p[2] );
				FilterTriWindingIntoCells( w, plane, &tris[endTri], tree->headnode );
			}
		}
#line 3490
		assert( soup.vertCount > 0 );
		soup.vertCount = PrepareTriSoupVertices( &bspVertices[soup.firstVert], soup.vertCount, &drawIndexes[soup.firstIndex], soup.indexCount, firstTri, firstTri->lightmapNum );
		assert( soup.vertCount > 0 );
		sources.xyz = bspVertices[soup.firstVert].xyz;
		sources.normal = bspVertices[soup.firstVert].normal;
		sources.st = bspVertices[soup.firstVert].st;
		sources.tangent = bspVertices[soup.firstVert].tangent;
		sources.binormal = bspVertices[soup.firstVert].binormal;
		CalculateTangentSpace( &sources, soup.vertCount, &drawIndexes[soup.firstIndex], soup.indexCount );
		PartitionSoup_r( &soup, true );
	}
}

#line 3508
static void BuildCellAabbTree( DiskGfxAabbTree *tree )
{
	GenericAabbTreeOptions	options;
	int						surfIndex;
	int						vertIndex;
	int						nodeCount;
	int						nodeIndex;
	const dtriangleSoup_t	*soup;
	vec3_t					bounds[2][MAX_AABB_TREE_STACK_ITEMS];

	if ( tree->surfaceCount <= MAX_AABB_TREE_LEAF_SURFACES )
	{
		tree->childCount = 0;
		assert( tree == &daabbtrees[numAABBTrees] );
		numAABBTrees++;
		return;
	}
	options.items = &diskTriSoups[tree->firstSurface];
	options.itemCount = tree->surfaceCount;
	options.itemSize = sizeof( dtriangleSoup_t );
	options.reorderBounds = 0;
	if ( tree->surfaceCount <= ARRAY_COUNT( bounds[0] ) )
	{
		options.mins = bounds[0];
		options.maxs = bounds[1];
	}
	else
	{
		options.mins = new vec3_t[tree->surfaceCount];
		options.maxs = new vec3_t[tree->surfaceCount];
	}
	options.nodes = new GenericAabbTree[MAX_MAP_AABB_TREES];
	options.maxNodes = MAX_MAP_AABB_TREES;
	options.minItemsPerLeaf = 4;
	options.maxLeafItems = MAX_AABB_TREE_LEAF_SURFACES;
	for ( surfIndex = 0; surfIndex < tree->surfaceCount; surfIndex++ )
	{
		soup = &diskTriSoups[tree->firstSurface + surfIndex];
		ClearBounds( options.mins[surfIndex], options.maxs[surfIndex] );
		for ( vertIndex = 0; vertIndex < soup->vertexCount; vertIndex++ )
			AddPointToBounds( bspVertices[soup->firstVertex + vertIndex].xyz, options.mins[surfIndex], options.maxs[surfIndex] );
	}
	nodeCount = BuildAabbTree( &options );
	if ( numAABBTrees + nodeCount > MAX_MAP_AABB_TREES )
		Error( "MAX_MAP_AABB_TREES (%i) exceeded\n", MAX_MAP_AABB_TREES );
	for ( nodeIndex = 0; nodeIndex < nodeCount; nodeIndex++ )
	{
		daabbtrees[numAABBTrees].firstSurface = options.nodes[nodeIndex].firstItem + tree->firstSurface;
		daabbtrees[numAABBTrees].surfaceCount = options.nodes[nodeIndex].itemCount;
		daabbtrees[numAABBTrees].childCount = options.nodes[nodeIndex].childCount;
		numAABBTrees++;
	}
	delete[] options.nodes;
	if ( options.mins != bounds[0] )
	{
		delete[] options.mins;
		delete[] options.maxs;
	}
}

static void AddShadowCasterTris( const triRecord_t *tris, int triCount )
{
	int		usage;
	int		triIndex;

	usage = ShaderCastsShadow( tris->si );
	if ( !usage )
		return;
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		const float *corners[3] = { triGlob.verts[tris[triIndex].vertIndex[0]].xyz, triGlob.verts[tris[triIndex].vertIndex[1]].xyz, triGlob.verts[tris[triIndex].vertIndex[2]].xyz };
		AddShadowCasterTri( usage, corners[0], corners[1], corners[2] );
	}
}

#line 3610
void EmitTriSoups( tree_t *tree, const int *indexMap )
{
	int				i;
	int				j;
	int				cellIndex;
	int				cullGroupIndex;
	int				triCount;
	bool			cellTreeStarted;
	DiskGfxAabbTree	*aabbTree;
	DiskGfxCullGroup	*cullGroup;

	if ( !entity_num )
	{
		memset( cellCullGroupBits, 0, sizeof( cellCullGroupBits ) );
		for ( i = 0; i < numCullGroups; i++ )
			ClearBounds( cullGroups[i].mins, cullGroups[i].maxs );
		for ( i = 0; i < numCells; i++ )
			dcells[i].aabbTreeIndex = -1;
	}
	qsort( triGlob.tris, triGlob.triCount, sizeof( triGlob.tris[0] ), CompareTrisForSoups );

	cellIndex = -1;
	cullGroupIndex = -1;
	cellTreeStarted = false;
	for ( i = 0; i < triGlob.triCount; i = j )
	{
		for ( j = i + 1; j < triGlob.triCount; j++ )
		{
			if ( j - i >= MAX_SOUP_TRIS )
				break;
			if ( triGlob.tris[j].cellIndex != triGlob.tris[i].cellIndex
				|| triGlob.tris[j].cullGroupIndex != triGlob.tris[i].cullGroupIndex
				|| triGlob.tris[j].si != triGlob.tris[i].si
				|| triGlob.tris[j].lightmapNum != triGlob.tris[i].lightmapNum )
				break;
		}
		if ( triGlob.tris[i].si->surfaceFlags & SURF_NODRAW )
		{
			if ( !entity_num )
				AddShadowCasterTris( &triGlob.tris[i], j - i );
			continue;
		}
		triCount = j - i;
#line 3651
		assert( j - i >= 1 );
		if ( !entity_num )
		{
			if ( triGlob.tris[i].cellIndex >= 0 )
			{
				if ( cellIndex != triGlob.tris[i].cellIndex )
				{
					cellIndex = triGlob.tris[i].cellIndex;
					cullGroupIndex = -1;
					if ( cellTreeStarted )
						BuildCellAabbTree( &daabbtrees[numAABBTrees] );
					dcells[cellIndex].aabbTreeIndex = numAABBTrees;
					daabbtrees[numAABBTrees].firstSurface = numTriangleSurfaces;
					daabbtrees[numAABBTrees].surfaceCount = 0;
					daabbtrees[numAABBTrees].childCount = 0;
					cellTreeStarted = true;
				}
			}
			else
			{
				assert( triGlob.tris[i].cullGroupIndex >= 0 );
				if ( cullGroupIndex != triGlob.tris[i].cullGroupIndex )
				{
					cullGroupIndex = triGlob.tris[i].cullGroupIndex;
					cellIndex = -1;
					cullGroups[cullGroupIndex].firstSurface = numTriangleSurfaces;
					cullGroups[cullGroupIndex].surfaceCount = 0;
				}
			}
		}
		ClusterTriRecords( &triGlob.tris[i], triCount, indexMap );
		EmitSoupFromRecords( &triGlob.tris[i], triCount, tree );
		if ( !entity_num )
		{
			if ( triGlob.tris[i].cellIndex >= 0 )
			{
				aabbTree = &daabbtrees[dcells[triGlob.tris[i].cellIndex].aabbTreeIndex];
				aabbTree->surfaceCount = numTriangleSurfaces - aabbTree->firstSurface;
			}
			else
			{
				cullGroup = &cullGroups[triGlob.tris[i].cullGroupIndex];
				cullGroup->surfaceCount = numTriangleSurfaces - cullGroup->firstSurface;
			}
		}
	}
	if ( cellIndex >= 0 && cellTreeStarted )
		BuildCellAabbTree( &daabbtrees[numAABBTrees] );

	if ( !entity_num )
	{
		for ( i = 0; i < numCells; i++ )
		{
			if ( dcells[i].aabbTreeIndex < 0 )
			{
				dcells[i].aabbTreeIndex = numAABBTrees;
				daabbtrees[numAABBTrees].firstSurface = 0;
				daabbtrees[numAABBTrees].surfaceCount = 0;
				daabbtrees[numAABBTrees].childCount = 0;
				BuildCellAabbTree( &daabbtrees[numAABBTrees] );
			}
		}
	}
}

// Optimize triangle soup vertices for the vertex cache per material and brush
// model entity, then copy them into diskGfxVertices.

#line 3721
#define	REORDER_INDEX_LIMIT		0x80000

struct triSurfReorder_t
{
	dtriangleSoup_t		*triSurf;
	int					firstVertex;
	int					lastVertex;
};

struct ReorderGlobals
{
	int					*newVertIndex;
	DWORD				*remapArray;
	int					*indices;
	unsigned short		*optimizedIndices;
};

static ReorderGlobals reorderGlob;

extern "C" qboolean	reorderTris;

static int RemapMaterialByName( int materialIndex, int *materialRemap, int remapCount )
{
	int		otherIndex;

	for ( otherIndex = 0; otherIndex < materialIndex; otherIndex++ )
	{
		if ( !stricmp( dshaders[otherIndex].material, dshaders[materialIndex].material ) )
		{
			materialRemap[materialIndex] = materialRemap[otherIndex];
			return remapCount;
		}
	}
	materialRemap[materialIndex] = remapCount;
	return remapCount + 1;
}

#line 3818
static void CopyReorderedVertex( int sourceIndex, int destIndex )
{
	assertMsg( Vec3IsNormalized( bspVertices[sourceIndex].normal ), va( "%g %g %g", bspVertices[sourceIndex].normal[0], bspVertices[sourceIndex].normal[1], bspVertices[sourceIndex].normal[2] ) );
	assertMsg( Vec3IsNormalized( bspVertices[sourceIndex].binormal ), va( "%g %g %g", bspVertices[sourceIndex].binormal[0], bspVertices[sourceIndex].binormal[1], bspVertices[sourceIndex].binormal[2] ) );
	assertMsg( Vec3IsNormalized( bspVertices[sourceIndex].tangent ), va( "%g %g %g", bspVertices[sourceIndex].tangent[0], bspVertices[sourceIndex].tangent[1], bspVertices[sourceIndex].tangent[2] ) );

	Vec3Copy( bspVertices[sourceIndex].xyz, diskGfxVertices[destIndex].xyz );
	Vec3Copy( bspVertices[sourceIndex].normal, diskGfxVertices[destIndex].normal );
	Byte4Copy( bspVertices[sourceIndex].color, diskGfxVertices[destIndex].color );
	diskGfxVertices[destIndex].texCoord[0] = bspVertices[sourceIndex].st[0];
	diskGfxVertices[destIndex].texCoord[1] = bspVertices[sourceIndex].st[1];
	diskGfxVertices[destIndex].lmapCoord[0] = bspVertices[sourceIndex].lightmap[0];
	diskGfxVertices[destIndex].lmapCoord[1] = bspVertices[sourceIndex].lightmap[1];
	Vec3Copy( bspVertices[sourceIndex].binormal, diskGfxVertices[destIndex].binormal );
	Vec3Copy( bspVertices[sourceIndex].tangent, diskGfxVertices[destIndex].tangent );
}

#line 3838
static bool AddTriSurfToReorder( const dtriangleSoup_t *triSurf, int *indices, int *indexCount, int *vertCount )
{
	int		indexOffset;
	int		vertIndex;
	int		newIndexCount;
	int		totalVertCount;

	newIndexCount = *indexCount;
	totalVertCount = *vertCount;
	for ( indexOffset = 0; indexOffset < triSurf->indexCount; indexOffset++ )
	{
		vertIndex = triSurf->firstVertex + drawIndexes[triSurf->firstIndex + indexOffset];
		assert( vertIndex >= 0 );
		if ( reorderGlob.newVertIndex[vertIndex] < 0 )
		{
			if ( totalVertCount >= USHRT_MAX )
			{
				for ( vertIndex = 0; vertIndex < numDrawVerts; vertIndex++ )
				{
					if ( reorderGlob.newVertIndex[vertIndex] >= *vertCount )
						reorderGlob.newVertIndex[vertIndex] = -1;
				}
				return false;
			}
			reorderGlob.newVertIndex[vertIndex] = (unsigned short)totalVertCount;
			assert( reorderGlob.newVertIndex[vertIndex] == totalVertCount );
			totalVertCount++;
		}
		indices[newIndexCount] = reorderGlob.newVertIndex[vertIndex];
		newIndexCount++;
	}
	*indexCount = newIndexCount;
	*vertCount = totalVertCount;
	return true;
}

#line 3876
static int ReorderTriSurfs( triSurfReorder_t *reorderList, int reorderCount )
{
	int					usedCount;
	int					reorderIndex;
	int					indexCount;
	int					newVertCount;
	int					newFirstVertex;
	int					firstIndex;
	int					surfIndexCount;
	int					indexOffset;
	int					vertIndex;
	int					oldVertIndex;
	dtriangleSoup_t		*triSurf;
	int					triIndex;

	assert( reorderList );
	assert( reorderCount > 0 );

	memset( reorderGlob.newVertIndex, 0xff, numDrawVerts * sizeof( reorderGlob.newVertIndex[0] ) );

	newVertCount = 0;
	indexCount = 0;
	for ( reorderIndex = 0; reorderIndex < reorderCount; reorderIndex++ )
	{
		triSurf = reorderList[reorderIndex].triSurf;
		assert( triSurf );
		if ( indexCount + triSurf->indexCount > REORDER_INDEX_LIMIT )
			break;
		if ( !AddTriSurfToReorder( triSurf, reorderGlob.indices, &indexCount, &newVertCount ) )
			break;
	}
	usedCount = reorderIndex;

#line 3908
	if ( !usedCount )
		Error( "No valid vertex groups.  This is a code bug.\n" );

	if ( reorderTris )
	{
		firstIndex = 0;
		for ( reorderIndex = 0; reorderIndex < usedCount; reorderIndex++ )
		{
			surfIndexCount = reorderList[reorderIndex].triSurf->indexCount;
			assertMsg( firstIndex + surfIndexCount <= REORDER_INDEX_LIMIT, va( "%i + %i", firstIndex, surfIndexCount ) );
			D3DXOptimizeFaces( &reorderGlob.indices[firstIndex], surfIndexCount / 3, newVertCount, TRUE, reorderGlob.remapArray );

			for ( triIndex = 0; triIndex * 3 < surfIndexCount; triIndex++ )
			{
				reorderGlob.optimizedIndices[firstIndex + reorderGlob.remapArray[triIndex] * 3 + 0] = reorderGlob.indices[firstIndex + triIndex * 3 + 0];
				reorderGlob.optimizedIndices[firstIndex + reorderGlob.remapArray[triIndex] * 3 + 1] = reorderGlob.indices[firstIndex + triIndex * 3 + 1];
				reorderGlob.optimizedIndices[firstIndex + reorderGlob.remapArray[triIndex] * 3 + 2] = reorderGlob.indices[firstIndex + triIndex * 3 + 2];
			}
			firstIndex += surfIndexCount;
		}

		D3DXOptimizeVertices( reorderGlob.optimizedIndices, indexCount / 3, newVertCount, FALSE, reorderGlob.remapArray );
	}
	else
	{
		for ( vertIndex = 0; vertIndex < indexCount; vertIndex++ )
			reorderGlob.remapArray[vertIndex] = (unsigned short)vertIndex;
	}

#line 3938
	newFirstVertex = diskVertCount;
	for ( vertIndex = 0; vertIndex < numDrawVerts; vertIndex++ )
	{
		if ( reorderGlob.newVertIndex[vertIndex] < 0 )
			continue;
		sanityCheck( reorderGlob.newVertIndex[vertIndex] >= 0 && reorderGlob.newVertIndex[vertIndex] < newVertCount );
		sanityCheck( reorderGlob.remapArray[reorderGlob.newVertIndex[vertIndex]] >= 0 && reorderGlob.remapArray[reorderGlob.newVertIndex[vertIndex]] < newVertCount );
		CopyReorderedVertex( vertIndex, newFirstVertex + reorderGlob.remapArray[reorderGlob.newVertIndex[vertIndex]] );
		diskVertCount++;
	}
	sanityCheck( diskVertCount == newFirstVertex + newVertCount );

	for ( reorderIndex = 0; reorderIndex < usedCount; reorderIndex++ )
	{
		triSurf = reorderList[reorderIndex].triSurf;
		for ( indexOffset = 0; indexOffset < triSurf->indexCount; indexOffset++ )
		{
			oldVertIndex = triSurf->firstVertex + drawIndexes[triSurf->firstIndex + indexOffset];
			sanityCheck( Vec3Compare( bspVertices[oldVertIndex].xyz, diskGfxVertices[newFirstVertex + reorderGlob.remapArray[reorderGlob.newVertIndex[oldVertIndex]]].xyz ) );
			drawIndexes[triSurf->firstIndex + indexOffset] = reorderGlob.remapArray[reorderGlob.newVertIndex[oldVertIndex]];
			sanityCheck( drawIndexes[triSurf->firstIndex + indexOffset] == reorderGlob.remapArray[reorderGlob.newVertIndex[oldVertIndex]] );
		}
		triSurf->firstVertex = newFirstVertex;
		triSurf->vertexCount = newVertCount;
	}
	return usedCount;
}

static int CompareReorderTriSurfs( const void *elem0, const void *elem1 )
{
	const triSurfReorder_t	*reorder0;
	const triSurfReorder_t	*reorder1;
	int						delta;

	reorder0 = (const triSurfReorder_t *)elem0;
	reorder1 = (const triSurfReorder_t *)elem1;
	delta = reorder0->firstVertex - reorder1->firstVertex;
	if ( delta )
		return delta;
	return reorder1->lastVertex - reorder0->lastVertex;
}

#line 3989
static void ReorderEntityTriSurfs( int entityIndex, triSurfReorder_t *reorderList, int reorderCount )
{
	int		reorderIndex;
	int		usedCount;

	assert( reorderList );
	assert( reorderCount > 0 );

	qsort( reorderList, reorderCount, sizeof( reorderList[0] ), CompareReorderTriSurfs );

	for ( reorderIndex = 0; reorderIndex < reorderCount; reorderIndex += usedCount )
	{
		usedCount = ReorderTriSurfs( &reorderList[reorderIndex], reorderCount - reorderIndex );
		assert( usedCount > 0 );
		assert( reorderIndex + usedCount <= reorderCount );
		if ( entityIndex && usedCount != reorderCount )
			Error( "brush model entity %i uses more than 65536 vertices of material '%s'", entityIndex, dshaders[reorderList[0].triSurf->materialIndex].material );
	}
}

#line 4009
static int NextEntityWithTriSurfs( int entityIndex )
{
	int		entityIndexNext;

	for ( entityIndexNext = entityIndex + 1; entityIndexNext != num_entities; entityIndexNext++ )
	{
		if ( entities[entityIndexNext].firstTriSurf )
			break;
	}
	assert( entityIndexNext == num_entities || entities[entityIndexNext].firstTriSurf > entities[entityIndex].firstTriSurf );
	return entityIndexNext;
}

#line 4022
void OptimizeTriangleSurfaces( void )
{
	int					materialRemap[MAX_MAP_MATERIALS];
	triSurfReorder_t	reorderList[MAX_MAP_TRIANGLE_SURFS];
	int					materialIndex;
	int					remapCount;
	int					nextRemap;
	int					remap;
	int					reorderCount;
	int					entityIndex;
	int					entityIndexNext;
	int					triSurfIndex;
	dtriangleSoup_t		*triSurf;
	int					indexOffset;
	int					vertIndex;

	assertWithInt( numTriangleSurfaces <= MAX_MAP_TRIANGLE_SURFS, numTriangleSurfaces );

	reorderGlob.newVertIndex = new int[numDrawVerts];
	reorderGlob.remapArray = new DWORD[REORDER_INDEX_LIMIT];
	reorderGlob.indices = new int[REORDER_INDEX_LIMIT];
	reorderGlob.optimizedIndices = new unsigned short[REORDER_INDEX_LIMIT];

	remapCount = 0;
	for ( materialIndex = 0; materialIndex < numShaders; materialIndex++ )
		remapCount = RemapMaterialByName( materialIndex, materialRemap, remapCount );

	nextRemap = 0;
	for ( materialIndex = 0; materialIndex < numShaders; materialIndex++ )
	{
		remap = materialRemap[materialIndex];
		if ( remap != nextRemap )
			continue;
		nextRemap++;

		entityIndex = 0;
		entityIndexNext = NextEntityWithTriSurfs( entityIndex );
		reorderCount = 0;
		for ( triSurfIndex = 0, triSurf = diskTriSoups; triSurfIndex < numTriangleSurfaces; triSurfIndex++, triSurf++ )
		{

			if ( entityIndexNext != num_entities && entities[entityIndexNext].firstTriSurf == triSurfIndex )
			{
				if ( reorderCount )
				{
					ReorderEntityTriSurfs( entityIndex, reorderList, reorderCount );
					reorderCount = 0;
				}
				entityIndex = entityIndexNext;
				entityIndexNext = NextEntityWithTriSurfs( entityIndex );
			}
			if ( materialRemap[triSurf->materialIndex] != remap )
				continue;
			assert( triSurf->indexCount > 0 );
			reorderList[reorderCount].triSurf = triSurf;
			reorderList[reorderCount].firstVertex = drawIndexes[triSurf->firstIndex];
			reorderList[reorderCount].lastVertex = drawIndexes[triSurf->firstIndex];
			for ( indexOffset = 1; indexOffset < triSurf->indexCount; indexOffset++ )
			{
				vertIndex = drawIndexes[triSurf->firstIndex + indexOffset];
				if ( reorderList[reorderCount].firstVertex > vertIndex )
					reorderList[reorderCount].firstVertex = vertIndex;
				else if ( reorderList[reorderCount].lastVertex < vertIndex )
					reorderList[reorderCount].lastVertex = vertIndex;
			}
			reorderList[reorderCount].firstVertex += triSurf->firstVertex;
			reorderList[reorderCount].lastVertex += triSurf->firstVertex;
			reorderCount++;
		}
		if ( reorderCount )
			ReorderEntityTriSurfs( entityIndex, reorderList, reorderCount );
	}

	delete[] reorderGlob.newVertIndex;
	delete[] reorderGlob.remapArray;
	delete[] reorderGlob.indices;
	delete[] reorderGlob.optimizedIndices;
}
static int MergeConcaveTriSurfAt( int surfIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize );
static int MergeConcaveTriSurfs( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown );

void MergeAllTriSurfsIntoConcave( tree_t *tree )
{
	int		cellCount;
	int		cellIndex;

	BeginConcaveMerge( 0x40000, TriSurfsMatch, true );
	SetTrisTransientMode( TRIS_TRANSIENT_MERGE_CHECK_COUNT, qfalse );
	cellCount = TrisGetCellListCount();
	for ( cellIndex = 0; cellIndex < cellCount; cellIndex++ )
		MergeTriSurfListIntoConcave( &triGlob.cellSurfs[cellIndex], triGlob.cellBounds[cellIndex][0], triGlob.cellBounds[cellIndex][1], tree, MergeConcaveTriSurfs );
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
	EndConcaveMerge();
}

static void Tris_FindPatchWindings( const mapDrawSurface_t *ds, tree_t *tree )
{
	mesh_t		base;
	mesh_t		*subdivided;
	mesh_t		*mesh;
	int			x;
	int			y;
	int			i;
	int			first;
	int			second;
	int			third;
	winding_t	*w[2];
	qboolean	valid[2];
	byte		colors[3][4];
	vec2_t		st[3];
	vec2_t		lmapCoords[3];
	vec4_t		plane[2];
	float		texVecs[2][2][4];
	float		lmapVecs[2][2][4];
	float		colorVecs[2][4][4];

	base.width = ds->patchWidth;
	base.height = ds->patchHeight;
	base.verts = ds->verts;
	subdivided = SubdivideMesh( base, ds->patchSubdivisions, 999.0f, NULL, NULL );
	PutMeshOnCurve( *subdivided );
	mesh = RemoveLinearMeshColumnsRows( subdivided, NULL, NULL );
	FreeMesh( subdivided );
	for ( x = 0; x < mesh->width - 1; x++ )
	{
		for ( y = 0; y < mesh->height - 1; y++ )
		{
			w[0] = AllocWinding( 4 );
			w[0]->numpoints = 3;
			first = ( y + 1 ) * mesh->width + x;
			second = first + 1;
			third = y * mesh->width + x + 1;
			Vec3Copy( mesh->verts[first].xyz, w[0]->p[0] );
			Vec2Copy( mesh->verts[first].st, st[0] );
			Vec2Copy( mesh->verts[first].lightmap, lmapCoords[0] );
			Byte4Copy( mesh->verts[first].color, colors[0] );
			Vec3Copy( mesh->verts[second].xyz, w[0]->p[1] );
			Vec2Copy( mesh->verts[second].st, st[1] );
			Vec2Copy( mesh->verts[second].lightmap, lmapCoords[1] );
			Byte4Copy( mesh->verts[second].color, colors[1] );
			Vec3Copy( mesh->verts[third].xyz, w[0]->p[2] );
			Vec2Copy( mesh->verts[third].st, st[2] );
			Vec2Copy( mesh->verts[third].lightmap, lmapCoords[2] );
			Byte4Copy( mesh->verts[third].color, colors[2] );
			valid[0] = PlaneFromPoints( plane[0], w[0]->p[0], w[0]->p[1], w[0]->p[2] );
			if ( valid[0] )
				DeriveTextureVectors( plane[0], w[0]->p[0], st[0], texVecs[0], lmapCoords[0], lmapVecs[0], colors[0], colorVecs[0] );
			else
				FreeWinding( w[0] );

			w[1] = AllocWinding( 3 );
			w[1]->numpoints = 3;
			first = y * mesh->width + x + 1;
			second = y * mesh->width + x;
			third = ( y + 1 ) * mesh->width + x;
			Vec3Copy( mesh->verts[first].xyz, w[1]->p[0] );
			Vec2Copy( mesh->verts[first].st, st[0] );
			Vec2Copy( mesh->verts[first].lightmap, lmapCoords[0] );
			Byte4Copy( mesh->verts[first].color, colors[0] );
			Vec3Copy( mesh->verts[second].xyz, w[1]->p[1] );
			Vec2Copy( mesh->verts[second].st, st[1] );
			Vec2Copy( mesh->verts[second].lightmap, lmapCoords[1] );
			Byte4Copy( mesh->verts[second].color, colors[1] );
			Vec3Copy( mesh->verts[third].xyz, w[1]->p[2] );
			Vec2Copy( mesh->verts[third].st, st[2] );
			Vec2Copy( mesh->verts[third].lightmap, lmapCoords[2] );
			Byte4Copy( mesh->verts[third].color, colors[2] );
			valid[1] = PlaneFromPoints( plane[1], w[1]->p[0], w[1]->p[1], w[1]->p[2] );
			if ( valid[1] )
				DeriveTextureVectors( plane[1], w[1]->p[0], st[0], texVecs[1], lmapCoords[0], lmapVecs[1], colors[0], colorVecs[1] );
			else
				FreeWinding( w[1] );

			if ( valid[0] && valid[1]
				&& WindingsCoplanar( w[0], plane[0], plane[1], plane[0][3], w[1], plane[1][3] )
				&& TexVecsEquivalentOnWindings( w[0], w[1], texVecs[0][0], texVecs[1][0], ds->mtlTex->width )
				&& TexVecsEquivalentOnWindings( w[0], w[1], texVecs[0][1], texVecs[1][1], ds->mtlTex->height )
				&& TexVecsEquivalentOnWindings( w[0], w[1], lmapVecs[0][0], lmapVecs[1][0], LIGHTMAP_SIZE )
				&& TexVecsEquivalentOnWindings( w[0], w[1], lmapVecs[0][1], lmapVecs[1][1], LIGHTMAP_SIZE ) )
			{
				Vec3Copy( w[1]->p[1], w[0]->p[3] );
				w[0]->numpoints = 4;
				FreeWinding( w[1] );
				valid[1] = qfalse;
			}
			for ( i = 0; i < 2; i++ )
			{
				if ( valid[i] )
					Tris_EmitWindingAsDrawSurf( tree, w[i], plane[i], ds, curveSmoothAngle, texVecs[i], lmapVecs[i], colorVecs[i] );
			}
		}
	}
	FreeMesh( mesh );
}

static void Tris_FindIndexedMeshWindings( const mapDrawSurface_t *ds, tree_t *tree )
{
	int			i;
	int			index;
	winding_t	*w;
	byte		colors[3][4];
	vec2_t		st[3];
	vec2_t		lmapCoords[3];
	vec4_t		plane;
	float		texVecs[2][4];
	float		lmapVecs[2][4];
	float		colorVecs[4][4];

	for ( i = 0; i < ds->indexCount; i += 3 )
	{
		w = AllocWinding( 3 );
		w->numpoints = 3;
		for ( int corner = 0; corner < 3; corner++ )
		{
			index = ds->indexes[i + corner];
			Vec3Copy( ds->verts[index].xyz, w->p[corner] );
			Vec2Copy( ds->verts[index].st, st[corner] );
			Vec2Copy( ds->verts[index].lightmap, lmapCoords[corner] );
			Byte4Copy( ds->verts[index].color, colors[corner] );
		}
		if ( PlaneFromPoints( plane, w->p[0], w->p[1], w->p[2] ) )
		{
			DeriveTextureVectors( plane, w->p[0], st[0], texVecs, lmapCoords[0], lmapVecs, colors[0], colorVecs );
			Tris_EmitWindingAsDrawSurf( tree, w, plane, ds, terrainSmoothAngle, texVecs, lmapVecs, colorVecs );
		}
	}
}

static void Tris_WindingFromBrushSide( const mapDrawSurface_t *ds, tree_t *tree )
{
	winding_t	*w;
	int			i;
	vec4_t		plane;
	float		texVecs[2][4];
	float		lmapVecs[2][4];
	float		colorVecs[4][4];
	vec3_t		positions[3];
	vec2_t		st[3];
	vec2_t		lmapCoords[3];

	w = AllocWinding( ds->vertCount );
	w->numpoints = ds->vertCount;
	for ( i = 0; i < ds->vertCount; i++ )
		Vec3Copy( ds->verts[i].xyz, w->p[i] );
	Vec3Copy( mapplanes[ds->side->planenum].normal, plane );
	plane[3] = mapplanes[ds->side->planenum].dist;
	Vec4Copy( ds->side->vecs[0], texVecs[0] );
	texVecs[0][3] -= FastRound( Vec3Dot( texVecs[0], ds->verts[0].xyz ) + texVecs[0][3] - ds->verts[0].st[0] );
	Vec4Copy( ds->side->vecs[1], texVecs[1] );
	texVecs[1][3] -= FastRound( Vec3Dot( texVecs[1], ds->verts[0].xyz ) + texVecs[1][3] - ds->verts[0].st[1] );
	if ( ds->lightmapNum != LIGHTMAP_NONE )
	{
		SelectSurfaceTextureTriangle( ds->verts, plane, ds->vertCount, plane[3], positions, st, lmapCoords );
		DeriveTextureVectors( plane, positions[0], NULL, NULL, lmapCoords[0], lmapVecs, NULL, NULL );
	}
	else
	{
		memset( lmapVecs[0], 0, sizeof( lmapVecs[0] ) );
		memset( lmapVecs[1], 0, sizeof( lmapVecs[1] ) );
	}
	colorVecs[0][0] = 0;
	colorVecs[0][1] = 0;
	colorVecs[0][2] = 0;
	colorVecs[0][3] = 255.0f;
	colorVecs[1][0] = 0;
	colorVecs[1][1] = 0;
	colorVecs[1][2] = 0;
	colorVecs[1][3] = 255.0f;
	colorVecs[2][0] = 0;
	colorVecs[2][1] = 0;
	colorVecs[2][2] = 0;
	colorVecs[2][3] = 255.0f;
	colorVecs[3][0] = 0;
	colorVecs[3][1] = 0;
	colorVecs[3][2] = 0;
	colorVecs[3][3] = 255.0f;
	Tris_EmitWindingAsDrawSurf( tree, w, plane, ds, brushSmoothAngle, texVecs, lmapVecs, colorVecs );
}

#line 1705
static void Tris_FindWindings( const entity_t *entity, tree_t *tree )
{
	int					drawSurfIndex;
	mapDrawSurface_t	*ds;

	memset( triGlob.cellSurfs, 0, TrisGetCellListCount() * sizeof( triGlob.cellSurfs[0] ) );
	triGlob.triCount = 0;
	triGlob.vertCount = 0;
	for ( drawSurfIndex = entity->firstDrawSurf; drawSurfIndex < numMapDrawSurfs; drawSurfIndex++ )
	{
		ds = &mapDrawSurfs[drawSurfIndex];
		if ( !ds->vertCount )
			continue;
		assert( ds->mtlTex );
		if ( ds->patch )
			Tris_FindPatchWindings( ds, tree );
		else if ( ds->triangleSoup )
			Tris_FindIndexedMeshWindings( ds, tree );
		else
			Tris_WindingFromBrushSide( ds, tree );
	}
	triGlob.originalVertCount = triGlob.vertCount;
}

#line 4117
void TesselateAllTriSurfs( void )
{
	int			listCount;
	int			listIndex;
	int			cellIndex;
	int			cullGroupIndex;
	triSurf_t	*surf;
	triSurf_t	*next;

	listCount = TrisGetCellListCount();
	for ( listIndex = 0; listIndex < listCount; listIndex++ )
	{
		if ( listIndex < numCells )
		{
			cellIndex = listIndex;
			cullGroupIndex = -1;
		}
		else
		{
			cellIndex = CELLNUM_UNKNOWN;
			cullGroupIndex = listIndex - numCells;
		}
		for ( surf = triGlob.cellSurfs[listIndex]; surf; surf = next )
		{
			TesselateTriSurf( surf, cellIndex, cullGroupIndex, EmitTesselatedTri );
			next = surf->visGroupNext;
			FreeTriSurf( surf );
		}
		triGlob.cellSurfs[listIndex] = NULL;
	}
}

static int MergeConcaveTriSurfs( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown )
{
	int		surfIndex;
	int		prevCount;

	do
	{
		prevCount = surfCount;
		for ( surfIndex = 0; surfIndex < surfCount; surfIndex++ )
			surfCount = MergeConcaveTriSurfAt( surfIndex, surfs, windings, surfCount, auxElemSize );
	} while ( prevCount != surfCount );
	return surfCount;
}

static int MergeConcaveTriSurfAt( int surfIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize )
{
	intWinding_t	*w0;
	intWinding_t	*w1;
	intWinding_t	*merged;
	triSurf_t		*surf;
	int				otherIndex;
	int				start0;
	int				start1;
	int				dupCount;
	int				newStart1;

	w0 = windings[surfIndex];
	for ( otherIndex = surfIndex + 1; otherIndex < surfCount; otherIndex++ )
	{
		w1 = windings[otherIndex];
		if ( !TriSurfsMergeable( surfs[surfIndex], surfs[otherIndex] ) )
			continue;
		dupCount = FindSharedIntWindingRun( w0, w1, &start0, &start1 );
		if ( !dupCount )
			continue;
		if ( dupCount == w0->ptCount )
		{
			surf = surfs[surfIndex];
			surfs[surfIndex] = surfs[otherIndex];
			surfs[otherIndex] = surf;
			windings[surfIndex] = w1;
			windings[otherIndex] = w0;
			w0 = windings[surfIndex];
			w1 = windings[otherIndex];
			newStart1 = (start0 + dupCount - 1) % w1->ptCount;
			start0 = (w0->ptCount - dupCount + start1 + 1) % w0->ptCount;
			start1 = newStart1;
		}
		if ( dupCount == w1->ptCount )
		{
			RemoveIntWindingRun( w0, auxElemSize, start0, dupCount );
			FreeTriSurf( surfs[otherIndex] );
			FreeIntWinding( w1 );
			surfCount--;
			memmove( &surfs[otherIndex], &surfs[otherIndex + 1], (surfCount - otherIndex) * sizeof( surfs[0] ) );
			memmove( &windings[otherIndex], &windings[otherIndex + 1], (surfCount - otherIndex) * sizeof( windings[0] ) );
			windings[surfCount] = NULL;
		}
		else
		{
			merged = MergeIntWindings( w0, w1, auxElemSize, surfIndex, otherIndex, start0, start1, dupCount );
			ExpandBounds( surfs[otherIndex]->mins, surfs[otherIndex]->maxs, surfs[surfIndex]->mins, surfs[surfIndex]->maxs );
			FreeTriSurf( surfs[otherIndex] );
			memmove( &surfs[otherIndex], &surfs[otherIndex + 1], (surfCount - otherIndex - 1) * sizeof( surfs[0] ) );
			FreeIntWinding( w0 );
			FreeIntWinding( w1 );
			surfCount--;
			windings[surfIndex] = merged;
			w0 = merged;
			memmove( &windings[otherIndex], &windings[otherIndex + 1], (surfCount - otherIndex) * sizeof( windings[0] ) );
			windings[surfCount] = NULL;
		}
		otherIndex = surfIndex;
	}
	return surfCount;
}

static void Tris_TriangulateWindings( tree_t *tree, const entity_t *entity )
{
	int		*vertRemap;

	TrisAllocGridTree();
	TrisBeginStep( "\nfinding triangle windings" );
	Tris_FindWindings( entity, tree );
	CalcTriCellBounds();
	TrisBeginStep( "coalescing coincident windings" );
	CoalesceAllTriSurfs();
	TrisBeginStep( "merging into concave windings" );
	MergeAllTriSurfsIntoConcave( tree );
	TrisBeginStep( "fixing t-junctions" );
	FixTriTJunctions();
	TrisBeginStep( "tethering holes to their concave windings" );
	ForEachTriSurf( TetherTriSurfHoles, (const triSurf_t *)0x2c152b08 ); // selected surface for diagnostics
	TrisBeginStep( "finding index mapping and snapping vertices" );
	SetTrisTransientMode( TRIS_TRANSIENT_WORIG, qtrue );
	EmitCellTriSurfVerts();
	vertRemap = BuildTriVertRemap();
	MergeCoincidentWindingVerts( vertRemap );
	SnapMergedVerts( triGlob.verts[0].xyz, sizeof( triGlob.verts[0] ), triGlob.vertCount, triGlob.originalVertCount, vertRemap );
	SnapTriSurfWindings( vertRemap );
	FreeMergedVerts( vertRemap );
	TrisBeginStep( "triangulating all windings" );
	TesselateAllTriSurfs();
	if ( !entity_num )
		printf( "%i self-tjunctions fixed\n%i degenerate tris removed\n", triGlob.selfTJunctionCount, triGlob.degenerateTriCount );
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
	TrisEndStep();
	TrisFreeGridTree();
}

extern "C" void EmitDrawSurfaces( entity_t *entity, tree_t *tree )
{
	int		*vertRemap;

	if ( entity->firstDrawSurf == numMapDrawSurfs )
	{
		entity->firstTriSurf = numTriangleSurfaces;
		return;
	}
	entity->firstTriSurf = numTriangleSurfaces;
	SetTJuncBounds( tree->mins, tree->maxs );
	Tris_TriangulateWindings( tree, entity );
	if ( !entity_num )
		printf( "smoothing normals...\n" );
	vertRemap = BuildTriVertRemap();
	SmoothTriVertNormals( vertRemap );
	if ( !entity_num )
		printf( "emitting triangles...\n" );
	EmitTriSoups( tree, vertRemap );
	if ( !entity_num )
	{
		printf( "%i vertices couldn't be merged because the textures point different ways\n", triGlob.unmergeableVertCount );
		EmitCellPortalsAndOccluders( entity, tree->headnode );
	}
	if ( entity->firstTriSurf == numTriangleSurfaces )
		entity->firstTriSurf = 0;
	FreeMergedVerts( vertRemap );
	FreeTriSurfProps();
}

#line 164
void ValidateTriLmapCoords( const winding_t *w, const triSurfProps_t *props )
{
	int		pointIndex;
	vec2_t	lmapCoord;

	if ( !w )
		return;
	if ( props->lightmapNum == LIGHTMAP_NONE )
		return;
	for ( pointIndex = 0; pointIndex < w->numpoints; pointIndex++ )
	{
		lmapCoord[0] = Vec3Dot( props->lmapVecs[0], w->p[pointIndex] ) + props->lmapVecs[0][3];
		lmapCoord[1] = Vec3Dot( props->lmapVecs[1], w->p[pointIndex] ) + props->lmapVecs[1][3];
		assertWithFloat( lmapCoord[0] >= -0.01f / LMAP_PAGE_MIN_SIZE && lmapCoord[0] <= 1 + 0.01f / LMAP_PAGE_MIN_SIZE, lmapCoord[0] );
		assertWithFloat( lmapCoord[1] >= -0.01f / LMAP_PAGE_MIN_SIZE && lmapCoord[1] <= 1 + 0.01f / LMAP_PAGE_MIN_SIZE, lmapCoord[1] );
	}
}

#include "tris_auxdata.h"
