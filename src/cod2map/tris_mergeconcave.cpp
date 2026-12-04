#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
extern "C" int ColinearEdge( vec3_t pointA, vec3_t pointB, vec3_t lineEnd, vec_t tolerance );
#include "tris.h"
#include "tris_auxdata.h"
#line 9
#include <float.h>

// Merge groups of coplanar triangle surfaces into concave windings with holes.
// Integer windings store point indices into a shared vertex map.

#line 16
struct MergeGlobals
{
	bool				(*GroupableCallback)( const triSurf_t *surf0, const triSurf_t *surf1 );
	int					holeMode;
	triSurf_t			**listHead;
	int					checkCount;
	triSurf_t			*checkSurf;
	triSurf_t			**surfs;
	int					surfLimit;
	int					surfCount;
	vec3_t				*vertMap;
	int					vertCount;
};

static MergeGlobals mergeGlob = { 0 };

#define	MAX_WINDINGS_PER_CONCAVE_GROUP	0x8000
#define	MAX_TRISURF_HOLES				((MAX_POINTS_ON_CONCAVE_WINDING - 3) / 5)
static bool BridgeBlockedAtPoint( const winding_t *w, const float *normal, const float *prev, const float *point, const float *next );
extern "C" vec_t WindingAreaWithKnownNormal( const winding_t *w, const vec3_t normal );
int GetTrisTransientMode( void );
void CopyTriVerts( const triVerts_t *from, int auxElemSize, triVerts_t *to );
void FixTJunctions( triSurf_t **surfs, int surfCount, triSurf_t *extraSurf );
void FindTriSurfHoles( triSurf_t *surf, tree_t *tree, int unknown );
bool SimplifyMergedTriSurf( triSurf_t *surf, float epsilon );
void ClearMergeSurfs( void );
inline int MinInt( int a, int b )
{
	if ( b - a >= 0 )
		return a;
	return b;
}

bool SegmentsCross2D( const float *a0, const float *a1, const float *b0, const float *b1, int axisX, int axisY )
{
	vec3_t	dir;
	float	sideB0;
	float	sideB1;
	float	sideA0;
	float	sideA1;

	Vec3Sub( a1, a0, dir );
	sideB0 = (b0[axisX] - a0[axisX]) * dir[axisY] - (b0[axisY] - a0[axisY]) * dir[axisX];
	sideB1 = (b1[axisX] - a0[axisX]) * dir[axisY] - (b1[axisY] - a0[axisY]) * dir[axisX];
	if ( (sideB0 <= -0.001f && sideB1 <= -0.001f) || (sideB0 >= 0.001f && sideB1 >= 0.001f) )
		return false;
	Vec3Sub( b1, b0, dir );
	sideA0 = (a0[axisX] - b0[axisX]) * dir[axisY] - (a0[axisY] - b0[axisY]) * dir[axisX];
	sideA1 = (a1[axisX] - b0[axisX]) * dir[axisY] - (a1[axisY] - b0[axisY]) * dir[axisX];
	if ( (sideA0 <= -0.001f && sideA1 <= -0.001f) || (sideA0 >= 0.001f && sideA1 >= 0.001f) )
		return false;
	if ( Vec3CompareEpsilon( a0, b0 ) )
		return false;
	if ( Vec3CompareEpsilon( a0, b1 ) )
		return false;
	if ( Vec3CompareEpsilon( a1, b0 ) )
		return false;
	if ( Vec3CompareEpsilon( a1, b1 ) )
		return false;
	if ( sideB0 * sideB0 < 1.0f / 256 && sideB1 * sideB1 < 1.0f / 256 && sideA0 * sideA0 < 1.0f / 256 && sideA1 * sideA1 < 1.0f / 256 )
		return false;
	return true;
}

bool EdgeCrossesWinding( const winding_t *w, const float *p0, const float *p1, int axisX, int axisY )
{
	int		prev;
	int		ptIndex;

	prev = w->numpoints - 1;
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		if ( SegmentsCross2D( w->p[prev], w->p[ptIndex], p0, p1, axisX, axisY ) )
			return true;
		prev = ptIndex;
	}
	return false;
}

static bool EdgeCrossesHoles( const triVerts_t *holes, int holeCount, const float *p0, const float *p1, int axisX, int axisY )
{
	int		holeIndex;

	for ( holeIndex = 0; holeIndex < holeCount; holeIndex++ )
	{
		if ( EdgeCrossesWinding( holes[holeIndex].w, p0, p1, axisX, axisY ) )
			return true;
	}
	return false;
}

static bool FindWindingPinch( const winding_t *w, int *start0, int *start1, int *end0, int *end1 )
{
	int		i;
	int		offset;
	int		j;
	int		next;
	int		prev;

	for ( i = 0; i < w->numpoints; i++ )
	{
		for ( offset = 3; offset < w->numpoints - 3; offset++ )
		{
			j = (offset + i) % w->numpoints;
			if ( !Vec3CompareCustomEpsilon( w->p[i], w->p[j], 0.1f ) )
				continue;
			next = (i + 1) % w->numpoints;
			prev = (w->numpoints + j - 1) % w->numpoints;
			if ( !Vec3CompareCustomEpsilon( w->p[next], w->p[prev], 0.1f ) )
				continue;
			*start0 = i;
			*start1 = j;
			if ( !i )
			{
				i = w->numpoints - 1;
				j = (j + 1) % w->numpoints;
				while ( Vec3CompareCustomEpsilon( w->p[i], w->p[j], 0.1f ) )
				{
					*start0 = i;
					*start1 = j;
					i--;
					j = (j + 1) % w->numpoints;
				}
			}
			do
			{
				*end0 = next;
				*end1 = prev;
				next = (next + 1) % w->numpoints;
				prev = (w->numpoints + prev - 1) % w->numpoints;
			} while ( *start0 != *end0 && Vec3CompareCustomEpsilon( w->p[next], w->p[prev], 0.1f ) );
			return true;
		}
	}
	return false;
}

static void AppendTriVertsRange( const triVerts_t *src, int start, int end, triVerts_t *dst, int auxElemSize )
{
	winding_t		*dstW;
	const winding_t	*srcW;
	const void		*srcAuxData;
	void			*dstAuxData;
	int				count;

	dstW = dst->w;
	srcW = src->w;
	srcAuxData = src->auxData;
	dstAuxData = dst->auxData;
	if ( start <= end )
	{
		count = end - start + 1;
		memcpy( dstW->p[dstW->numpoints], srcW->p[start], count * sizeof( vec3_t ) );
		if ( auxElemSize )
			CopyAuxData( auxElemSize, srcAuxData, start, count, dstAuxData, dstW->numpoints );
		dstW->numpoints += count;
	}
	else
	{
		count = srcW->numpoints - start;
		memcpy( dstW->p[dstW->numpoints], srcW->p[start], count * sizeof( vec3_t ) );
		if ( auxElemSize )
			CopyAuxData( auxElemSize, srcAuxData, start, count, dstAuxData, dstW->numpoints );
		dstW->numpoints += count;
		count = end + 1;
		memcpy( dstW->p[dstW->numpoints], srcW->p[0], count * sizeof( vec3_t ) );
		if ( auxElemSize )
			CopyAuxData( auxElemSize, srcAuxData, 0, count, dstAuxData, dstW->numpoints );
		dstW->numpoints += count;
	}
}

static void ExtractTriVertsArc( int auxElemSize, triVerts_t *dst, const triVerts_t *src, int start, int end )
{
	int		count;

	count = end - start;
	if ( count < 0 )
		count += src->w->numpoints;
	dst->w = AllocWinding( count );
	if ( auxElemSize )
		dst->auxData = new byte[auxElemSize * count];
	else
		dst->auxData = NULL;
	dst->w->numpoints = 0;
	AppendTriVertsRange( src, start, (src->w->numpoints + end - 1) % src->w->numpoints, dst, auxElemSize );
}

static bool BridgeBlockedAtPoint( const winding_t *w, const float *normal, const float *prev, const float *point, const float *next )
{
	vec3_t	edges[2];
	vec4_t	planes[2];
	int		planeIndex;
	int		needed;
	int		ptIndex;
	int		prevIndex;
	int		prevPrevIndex;
	float	dist[2];

	VectorSubtract( point, prev, edges[0] );
	Vec3Sub( next, point, edges[1] );
	for ( planeIndex = 0; planeIndex < 2; planeIndex++ )
	{
		Vec3Cross( edges[planeIndex], normal, planes[planeIndex] );
		Vec3Normalize( planes[planeIndex] );
		planes[planeIndex][3] = DotProduct( planes[planeIndex], point ) + 0.01f;
	}
	dist[0] = Vec3Dot( planes[0], next ) - planes[0][3];
#line 224
	if ( dist[0] > 0 )
		needed = 2;
	else
		needed = 1;
	prevPrevIndex = w->numpoints - 2;
	prevIndex = w->numpoints - 1;
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		if ( Vec3CompareEpsilon( w->p[prevIndex], point ) )
		{
			dist[0] = Vec3Dot( planes[0], w->p[prevPrevIndex] ) - planes[0][3];
			dist[1] = Vec3Dot( planes[1], w->p[prevPrevIndex] ) - planes[1][3];
			if ( (dist[0] > 0) + (dist[1] > 0) >= needed )
				return true;
			dist[0] = Vec3Dot( planes[0], w->p[ptIndex] ) - planes[0][3];
			dist[1] = Vec3Dot( planes[1], w->p[ptIndex] ) - planes[1][3];
			if ( (dist[0] > 0) + (dist[1] > 0) >= needed )
				return true;
		}
		prevPrevIndex = prevIndex;
		prevIndex = ptIndex;
	}
	return false;
}

#line 302
static void MergeHoleIntoTriVerts( triVerts_t *vertsInner, triVerts_t *vertsOuter, int innerIndex, int outerIndex, int auxElemSize, triVerts_t *verts )
{
	int		innerCount;
	int		outerCount;
	int		lastInner;
	bool	shared;

	assert( verts );
	assert( vertsInner );
	assert( vertsOuter );

	assert( verts->w );
	assert( vertsInner->w );
	assert( vertsOuter->w );

	assert( verts != vertsInner );
	assert( verts != vertsOuter );
	assert( vertsInner != vertsOuter );

	assert( verts->w != vertsInner->w );
	assert( verts->w != vertsOuter->w );
	assert( vertsInner->w != vertsOuter->w );

	innerCount = vertsInner->w->numpoints;
	outerCount = vertsOuter->w->numpoints;
	lastInner = innerCount;
	shared = Vec3Compare( vertsInner->w->p[innerIndex], vertsOuter->w->p[outerIndex] );
	if ( shared )
		lastInner--;
	verts->w->numpoints = 0;
	AppendTriVertsRange( vertsInner, (innerIndex + 1) % innerCount, (lastInner + innerIndex) % innerCount, verts, auxElemSize );
	AppendTriVertsRange( vertsOuter, outerIndex, (outerCount + outerIndex - 1) % outerCount, verts, auxElemSize );
	AppendTriVertsRange( vertsOuter, outerIndex, outerIndex, verts, auxElemSize );
	if ( !shared )
		AppendTriVertsRange( vertsInner, innerIndex, innerIndex, verts, auxElemSize );
}

#line 352
static bool FindHoleBridge( const float *plane, const winding_t *wInner, const winding_t *wOuter, const triVerts_t *holes, int holeCount, int *innerIndex, int *outerIndex, float *bestDistSq )
{
	int		axisX;
	int		axisY;
	int		i;
	int		j;
	int		prevI;
	int		nextI;
	int		prevJ;
	int		nextJ;
	vec3_t	delta;
	float	distSq;
	bool	found;

	assert( plane );
	assert( wInner );
	assert( wOuter );
	assert( wInner != wOuter );
	assert( WindingAreaWithKnownNormal( wOuter, plane ) >= 0 );
	assert( WindingAreaWithKnownNormal( wInner, plane ) <= 0 );

	Vec3ProjectionCoords( plane, &axisX, &axisY );
	found = false;
	for ( i = 0; i < wInner->numpoints; i++ )
	{
		prevI = (wInner->numpoints + i - 1) % wInner->numpoints;
		nextI = (i + 1) % wInner->numpoints;
		for ( j = 0; j < wOuter->numpoints; j++ )
		{
			Vec3Sub( wInner->p[i], wOuter->p[j], delta );
			distSq = Vec3LengthSq( delta );
			if ( distSq >= *bestDistSq )
				continue;
			prevJ = (wOuter->numpoints + j - 1) % wOuter->numpoints;
			nextJ = (j + 1) % wOuter->numpoints;
			if ( EdgeCrossesWinding( wInner, wInner->p[i], wOuter->p[j], axisX, axisY ) )
				continue;
			if ( EdgeCrossesWinding( wOuter, wInner->p[i], wOuter->p[j], axisX, axisY ) )
				continue;
			if ( BridgeBlockedAtPoint( wInner, plane, wOuter->p[j], wInner->p[i], wInner->p[nextI] )
				|| BridgeBlockedAtPoint( wInner, plane, wInner->p[prevI], wInner->p[i], wOuter->p[j] )
				|| BridgeBlockedAtPoint( wOuter, plane, wOuter->p[prevJ], wOuter->p[j], wInner->p[i] )
				|| BridgeBlockedAtPoint( wOuter, plane, wInner->p[i], wOuter->p[j], wOuter->p[nextJ] ) )
				continue;
			if ( EdgeCrossesHoles( holes, holeCount, wInner->p[i], wOuter->p[j], axisX, axisY ) )
				continue;
			*bestDistSq = distSq;
			*innerIndex = i;
			*outerIndex = j;
			found = true;
		}
	}
	return found;
}

#line 425
static int AddTriSurfHole( triVerts_t *verts, float area, const float *plane, triVerts_t *holes, float *holeArea, int holeCount, int auxElemSize, int unknown )
{
	int			start0;
	int			start1;
	int			end0;
	int			end1;
	triVerts_t	subVerts[2];
	float		subArea[2];
	int			subIndex;
	int			holeIndex;

	assert( verts );
	assert( verts->w );
	assertWithInt( verts->w->numpoints >= 3, verts->w->numpoints );
	assert( area < 0 );
	assert( plane );
	assert( holes );
	assert( holeArea );
	assertWithInt( holeCount >= 0 && holeCount + 1 < MAX_TRISURF_HOLES, holeCount );

	if ( FindWindingPinch( verts->w, &start0, &start1, &end0, &end1 ) )
	{
		if ( start0 == end0 )
		{
			FreeTriVerts( verts );
			return holeCount;
		}
		ExtractTriVertsArc( auxElemSize, &subVerts[0], verts, start1, start0 );
		ExtractTriVertsArc( auxElemSize, &subVerts[1], verts, end0, end1 );
		FreeTriVerts( verts );
		for ( subIndex = 0; subIndex < 2; subIndex++ )
		{
			subArea[subIndex] = WindingAreaWithKnownNormal( subVerts[subIndex].w, plane );
			if ( subArea[subIndex] >= 0 )
				FreeTriVerts( &subVerts[subIndex] );
			else
				holeCount = AddTriSurfHole( &subVerts[subIndex], subArea[subIndex], plane, holes, holeArea, holeCount, auxElemSize, unknown );
		}
		return holeCount;
	}

	for ( holeIndex = holeCount; holeIndex > 0 && holeArea[holeIndex - 1] < -area; holeIndex-- )
	{
		holes[holeIndex] = holes[holeIndex - 1];
		holeArea[holeIndex] = holeArea[holeIndex - 1];
	}
	holes[holeIndex] = *verts;
	holeArea[holeIndex] = -area;
	return holeCount + 1;
}

#line 500
static int SplitTriVertsHoles( triVerts_t *verts, const float *plane, triVerts_t *holes, float *holeArea, int auxElemSize, int unknown )
{
	int			start0;
	int			start1;
	int			end0;
	int			end1;
	int			holeCount;
	triVerts_t	subVerts[2];
	float		subArea[2];
	int			outerIndex;
	int			innerIndex;
	int			subPtCount;

	holeCount = 0;
	while ( FindWindingPinch( verts->w, &start0, &start1, &end0, &end1 ) )
	{
		if ( start0 == end0 )
			return -1;
		if ( start1 == end0 )
		{
			assert( start0 == end1 );
			end0 = start0;
			end1 = start1;
			assert( start1 != start0 );
		}
		else
		{
			assert( start0 != end1 );
		}

		subPtCount = start0 - start1;
		if ( subPtCount < 0 )
			subPtCount += verts->w->numpoints;
		subVerts[0].w = AllocWinding( subPtCount );
		if ( auxElemSize )
			subVerts[0].auxData = new byte[auxElemSize * subPtCount];
		else
			subVerts[0].auxData = NULL;
		subVerts[0].w->numpoints = 0;
		AppendTriVertsRange( verts, start1, (verts->w->numpoints + start0 - 1) % verts->w->numpoints, &subVerts[0], auxElemSize );

		subPtCount = end1 - end0;
		if ( subPtCount < 0 )
			subPtCount += verts->w->numpoints;
		subVerts[1].w = AllocWinding( subPtCount );
		if ( auxElemSize )
			subVerts[1].auxData = new byte[auxElemSize * subPtCount];
		else
			subVerts[1].auxData = NULL;
		subVerts[1].w->numpoints = 0;
		AppendTriVertsRange( verts, end0, (verts->w->numpoints + end1 - 1) % verts->w->numpoints, &subVerts[1], auxElemSize );
		subArea[0] = WindingAreaWithKnownNormal( subVerts[0].w, plane );
		subArea[1] = WindingAreaWithKnownNormal( subVerts[1].w, plane );
		if ( (subArea[0] >= 0 && subArea[1] >= 0) || start0 == end0 )
		{
			outerIndex = subArea[1] > subArea[0];
			FreeTriVerts( &subVerts[1 - outerIndex] );
		}
		else
		{
			sanityCheckMsg( subArea[0] >= 0 || subArea[1] >= 0, va( "%g, %g", subArea[0], subArea[1] ) );
			if ( subArea[0] < 0 )
			{
				innerIndex = 0;
				outerIndex = 1;
			}
			else
			{
				innerIndex = 1;
				outerIndex = 0;
			}
			sanityCheckMsg( subArea[outerIndex] > -subArea[innerIndex], va( "%g > %g", subArea[outerIndex], -subArea[innerIndex] ) );
			holeCount = AddTriSurfHole( &subVerts[innerIndex], subArea[innerIndex], plane, holes, holeArea, holeCount, auxElemSize, unknown );
		}
		FreeTriVerts( verts );
		*verts = subVerts[outerIndex];
	}
	return holeCount;
}

static byte TriSurfHoleWindingInSolid_r( winding_t *w, const float *plane, node_t *node )
{
	plane_t		*nodePlane;
	float		dot;
	winding_t	*front;
	winding_t	*back;
	byte		inSolid;

	if ( !w )
		return false;
	if ( node->cellnum != CELLNUM_UNKNOWN )
	{
		FreeWinding( w );
		return node->cellnum != CELLNUM_SOLID;
	}
	nodePlane = &mapplanes[node->planenum];
	dot = Vec3Dot( nodePlane->normal, plane );
	if ( dot > 0.999f && fabs( plane[3] - nodePlane->dist ) < 0.001f )
		return TriSurfHoleWindingInSolid_r( w, plane, node->children[0] );
	if ( dot < -0.999f && fabs( nodePlane->dist + plane[3] ) < 0.001f )
		return TriSurfHoleWindingInSolid_r( w, plane, node->children[1] );
	ClipWindingEpsilon( w, nodePlane->normal, nodePlane->dist, 0.1f, &front, &back, qfalse );
	inSolid = TriSurfHoleWindingInSolid_r( front, plane, node->children[0] );
	if ( !inSolid )
		inSolid = TriSurfHoleWindingInSolid_r( back, plane, node->children[1] );
	FreeWinding( w );
	return inSolid;
}

#line 619
static bool IsRealTriSurfHole( tree_t *tree, winding_t *w, float area, const float *plane )
{
	winding_t	*reversed;

	assert( w );
	if ( area < 0.0625f )
		return false;
	if ( !tree )
		return true;
	if ( w->numpoints * 64.001f < area )
		return true;
	reversed = ReverseWinding( w );
	if ( TriSurfHoleWindingInSolid_r( reversed, plane, tree->headnode ) )
		return true;
	return false;
}

#line 841
intWinding_t *AllocIntWinding( int ptCount, int auxElemSize )
{
	intWinding_t	*w;
	int				size;

	assertWithInt( ptCount > 0, ptCount );
	assertWithInt( auxElemSize >= 0, auxElemSize );

	size = (int)&((intWinding_t *)0)->pts[ptCount];
	w = (intWinding_t *)new byte[size];
	if ( !w )
		Error( "Out of memory on %i-point integer winding", ptCount );
	memset( w, 0, size );
	if ( auxElemSize )
	{
		w->auxData = new byte[ptCount * auxElemSize];
		if ( !w->auxData )
			Error( "Out of memory on %i bytes of aux data for %i-point integer winding", ptCount * auxElemSize, ptCount );
	}
	return w;
}

#line 864
void FreeIntWinding( intWinding_t *w )
{
	assert( w );
	delete[] w->auxData;
	delete[] (byte *)w;
}

#line 873
intWinding_t *CopyIntWinding( const intWinding_t *w, int auxElemSize )
{
	intWinding_t	*copy;

	assert( w );
	assertWithInt( auxElemSize >= 0, auxElemSize );
	copy = AllocIntWinding( w->ptCount, auxElemSize );
	memcpy( copy, w, (int)&((intWinding_t *)0)->pts[w->ptCount] );
	if ( auxElemSize )
		memcpy( copy->auxData, w->auxData, w->ptCount * auxElemSize );
	return copy;
}

#line 889
static void IntWindingToTriVerts( intWinding_t *intWinding, triVerts_t *verts )
{
	int		ptIndex;

	assert( intWinding );
	verts->w = AllocWinding( intWinding->ptCount );
	verts->w->numpoints = intWinding->ptCount;
	for ( ptIndex = 0; ptIndex < intWinding->ptCount; ptIndex++ )
		Vec3Copy( mergeGlob.vertMap[intWinding->pts[ptIndex]], verts->w->p[ptIndex] );
	verts->auxData = intWinding->auxData;
	intWinding->auxData = NULL;
}


void FindTriSurfHoles( triSurf_t *surf, tree_t *tree, int unknown )
{
	triVerts_t	holes[MAX_TRISURF_HOLES];
	float		holeArea[MAX_TRISURF_HOLES];
	triVerts_t	verts;
	int			holeCount;
	int			holeIndex;

	surf->holeCount = 0;
	surf->holes = NULL;
	if ( surf->verts.w->numpoints <= 8 )
		return;
	CopyTriVerts( &surf->verts, surf->auxElemSize, &verts );
	holeCount = SplitTriVertsHoles( &verts, surf->props->plane, holes, holeArea, surf->auxElemSize, unknown );
	if ( holeCount <= 0 )
	{
		FreeTriVerts( &verts );
		return;
	}
	for ( holeIndex = 0; holeIndex < holeCount; holeIndex++ )
	{
		if ( !IsRealTriSurfHole( tree, holes[holeIndex].w, holeArea[holeIndex], surf->props->plane ) )
		{
			FreeTriVerts( &holes[holeIndex] );
			continue;
		}
		holes[surf->holeCount] = holes[holeIndex];
		surf->holeCount++;
	}
	if ( surf->holeCount )
	{
		surf->holes = new triVerts_t[surf->holeCount];
		memcpy( surf->holes, holes, surf->holeCount * sizeof( holes[0] ) );
	}
	FreeTriVerts( &surf->verts );
	surf->verts = verts;
}

#line 699
void TetherTriSurfHoles( triSurf_t *surf, bool isSelected )
{
	int			originalPointCount;
	int			holeIndex;
	int			chosenHoleIndex;
	int			innerIndex;
	int			outerIndex;
	float		bestDistSq;
	triVerts_t	verts;
	triVerts_t	baseVerts;

	if ( !surf->holeCount )
		return;
	originalPointCount = surf->verts.w->numpoints;
	for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		originalPointCount += surf->holes[holeIndex].w->numpoints + 2;
	verts.w = AllocWinding( originalPointCount );
	sanityCheck( verts.w->numpoints == 0 );

	if ( surf->auxElemSize )
		verts.auxData = new byte[originalPointCount * surf->auxElemSize];
	else
		verts.auxData = NULL;

	//
	// Each pass picks the hole vertex that can be joined to the outer winding by
	// the shortest bridge edge that crosses no winding edge and no other hole,
	// then splices that hole into the outer winding along the bridge:
	//
	//   outer:  ... o[j-1] o[j] o[j+1] ...
	//   hole:   ... h[i-1] h[i] h[i+1] ...
	//   merged: h[i+1] ... h[i-1] h[i] o[j] o[j+1] ... o[j-1] o[j] h[i]
	//
	// The bridge is walked once in each direction, so the merged winding covers
	// the same area without the hole.  The merged winding becomes the outer
	// winding of the next pass, until no holes are left.
	//
	// A hole vertex that coincides with its outer vertex is not repeated, so
	// such a splice adds one point less than the two bridge points reserved
	// per hole in originalPointCount; verts is allocated once for the worst
	// case and reused by every pass.
	//

	baseVerts = surf->verts;
	while ( surf->holeCount )
	{
		innerIndex = 0;
		outerIndex = 0;
		bestDistSq = FLT_MAX;
		chosenHoleIndex = -1;
		for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		{
			assert( originalPointCount >= surf->holes[holeIndex].w->numpoints + baseVerts.w->numpoints + 2 );
			if ( FindHoleBridge( surf->props->plane, surf->holes[holeIndex].w, baseVerts.w, surf->holes, surf->holeCount, &innerIndex, &outerIndex, &bestDistSq ) )
				chosenHoleIndex = holeIndex;
		}
		assert( chosenHoleIndex >= 0 );
		MergeHoleIntoTriVerts( &surf->holes[chosenHoleIndex], &baseVerts, innerIndex, outerIndex, surf->auxElemSize, &verts );
		FreeWinding( baseVerts.w );
		FreeWinding( surf->holes[chosenHoleIndex].w );
		delete[] baseVerts.auxData;
		delete[] surf->holes[chosenHoleIndex].auxData;
		surf->holeCount--;
		surf->holes[chosenHoleIndex] = surf->holes[surf->holeCount];
		if ( surf->holeCount )
		{
			baseVerts.w = CopyWinding( verts.w );
			if ( surf->auxElemSize )
			{
				baseVerts.auxData = new byte[surf->auxElemSize * verts.w->numpoints];
				memcpy( baseVerts.auxData, verts.auxData, surf->auxElemSize * verts.w->numpoints );
			}
		}
	}
	delete[] surf->holes;
	surf->verts.w = verts.w;
	surf->holes = NULL;
	surf->verts.auxData = verts.auxData;
}

void ShiftAuxData( int auxElemSize, void *auxData, int start, int shift, int end );

#line 803
int RemoveWindingSpikes( int ptCount, int *indices, void *auxData, int auxElemSize )
{
	int		i;
	int		im1;
	int		im2;

restart:
	im2 = ptCount - 2;
	im1 = ptCount - 1;
	for ( i = 0; i < ptCount; i++ )
	{
		if ( indices[im2] == indices[i] )
		{
			ptCount -= 2;
			if ( ptCount < 3 )
				return 0;
			if ( im1 != ptCount && im2 != ptCount )
			{
				if ( !im1 )
				{
					memmove( indices, indices + 2, ptCount * sizeof( indices[0] ) );
					if ( auxElemSize )
						ShiftAuxData( auxElemSize, auxData, 0, 2, ptCount );
				}
				else
				{
					assert( ptCount + 2 - i > 0 );
					assert( im2 < i );
					memmove( &indices[im2], &indices[i], (ptCount - im2) * sizeof( indices[0] ) );
					if ( auxElemSize )
						ShiftAuxData( auxElemSize, auxData, im2, 2, ptCount );
				}
			}
			goto restart;
		}
		im2 = im1;
		im1 = i;
	}
	return ptCount;
}

static int AddVertToMap( const vec3_t xyz )
{
	int		vertIndex;

	for ( vertIndex = 0; vertIndex < mergeGlob.vertCount; vertIndex++ )
	{
		if ( Vec3CompareCustomEpsilon( xyz, mergeGlob.vertMap[vertIndex], 0.1f ) )
			return vertIndex;
	}
	Vec3Copy( xyz, mergeGlob.vertMap[vertIndex] );
	mergeGlob.vertCount++;
	return vertIndex;
}

#line 921
static intWinding_t *IntWindingFromTriVerts( const triVerts_t *verts, int auxElemSize )
{
	int				indices[1024];
	void			*auxData;
	int				ptIndex;
	int				indexCount;
	intWinding_t	*w;

	if ( auxElemSize )
		auxData = new byte[auxElemSize * verts->w->numpoints];
	else
		auxData = NULL;
	assert( verts->w->numpoints <= ARRAY_COUNT( indices ) );
	indexCount = 0;
	for ( ptIndex = 0; ptIndex < verts->w->numpoints; ptIndex++ )
	{
		indices[indexCount] = AddVertToMap( verts->w->p[ptIndex] );
		if ( !indexCount || indices[indexCount] != indices[indexCount - 1] )
		{
			if ( auxElemSize )
				CopyAuxData( auxElemSize, verts->auxData, ptIndex, 1, auxData, indexCount );
			indexCount++;
		}
	}
	while ( indexCount && indices[indexCount - 1] == indices[0] )
		indexCount--;
	if ( indexCount >= 3 && (indexCount = RemoveWindingSpikes( indexCount, indices, auxData, auxElemSize )) >= 3 )
	{
		w = AllocIntWinding( indexCount, auxElemSize );
		w->ptCount = indexCount;
		memcpy( w->pts, indices, indexCount * sizeof( indices[0] ) );
		if ( auxElemSize )
			memcpy( w->auxData, auxData, indexCount * auxElemSize );
	}
	else
	{
		w = NULL;
	}
	delete[] auxData;
	return w;
}

#line 969
static void BuildIntWindings( intWinding_t **windings, int extraVertCount )
{
	int		surfIndex;
	int		vertCount;

	assert( mergeGlob.vertMap == NULL );
	assert( mergeGlob.vertCount == 0 );
	vertCount = extraVertCount;
	for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
		vertCount += mergeGlob.surfs[surfIndex]->verts.w->numpoints;
	mergeGlob.vertMap = new vec3_t[vertCount];
	mergeGlob.vertCount = 0;
	for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; )
	{
		windings[surfIndex] = IntWindingFromTriVerts( &mergeGlob.surfs[surfIndex]->verts, mergeGlob.surfs[surfIndex]->auxElemSize );
		FreeTriVerts( &mergeGlob.surfs[surfIndex]->verts );
		if ( windings[surfIndex] )
		{
			surfIndex++;
		}
		else
		{
			mergeGlob.surfCount--;
			FreeTriSurf( mergeGlob.surfs[surfIndex] );
			memmove( &mergeGlob.surfs[surfIndex], &mergeGlob.surfs[surfIndex + 1], (mergeGlob.surfCount - surfIndex) * sizeof( mergeGlob.surfs[0] ) );
		}
	}
}

#line 1002
static void FreeVertMap( void )
{
	assert( mergeGlob.vertMap );
	delete[] mergeGlob.vertMap;
	mergeGlob.vertMap = NULL;
	mergeGlob.vertCount = 0;
}

static bool CanRemoveWindingPoint( int start, const winding_t *w, int end, int axisX, int axisY )
{
	int		k0;
	int		k1;

	k0 = (start + 1) % w->numpoints;
	k1 = (start + 2) % w->numpoints;
	while ( k1 != end )
	{
		if ( SegmentsCross2D( w->p[end], w->p[start], w->p[k0], w->p[k1], axisX, axisY ) )
			return false;
		k0 = k1;
		k1 = (k1 + 1) % w->numpoints;
	}
	return true;
}

#line 1029
static void RemoveCollinearTriVertsPoints( triVerts_t *verts, int auxElemSize, int axisX, int axisY, float epsilon )
{
	winding_t	*w;
	byte		*auxData;
	int			i;
	int			next;
	int			nextNext;

	assert( verts );
	assert( verts->w );
	auxData = (byte *)verts->auxData;
	w = verts->w;
	for ( i = 0; i < w->numpoints; )
	{
		next = (i + 1) % w->numpoints;
		nextNext = (i + 2) % w->numpoints;
		if ( (ColinearEdge( w->p[i], w->p[next], w->p[nextNext], epsilon ) || Vec3CompareCustomEpsilon( w->p[next], w->p[nextNext], epsilon ))
			&& CanRemoveWindingPoint( nextNext, w, i, axisX, axisY ) )
		{
			w->numpoints--;
			if ( nextNext )
			{
				memmove( w->p[next], w->p[nextNext], (w->numpoints - next) * sizeof( w->p[0] ) );
				if ( auxElemSize )
					memmove( auxData + next * auxElemSize, auxData + (next + 1) * auxElemSize, (w->numpoints - next) * auxElemSize );
			}
		}
		else
		{
			i++;
		}
	}
}

bool SimplifyMergedTriSurf( triSurf_t *surf, float epsilon )
{
	int		axisX;
	int		axisY;
	int		holeIndex;

	Vec3ProjectionCoords( surf->props->plane, &axisX, &axisY );
	RemoveCollinearTriVertsPoints( &surf->verts, surf->auxElemSize, axisX, axisY, epsilon );
	if ( surf->verts.w->numpoints < 3 )
		return false;
	for ( holeIndex = 0; holeIndex < surf->holeCount; )
	{
		RemoveCollinearTriVertsPoints( &surf->holes[holeIndex], surf->auxElemSize, axisX, axisY, epsilon );
		if ( surf->holes[holeIndex].w->numpoints >= 3 && WindingAreaWithKnownNormal( surf->holes[holeIndex].w, surf->props->plane ) < 0 )
		{
			holeIndex++;
			continue;
		}
		FreeWinding( surf->holes[holeIndex].w );
		delete[] surf->holes[holeIndex].auxData;
		surf->holeCount--;
		if ( !surf->holeCount )
		{
			delete[] surf->holes;
			surf->holes = NULL;
			return true;
		}
		surf->holes[holeIndex] = surf->holes[surf->holeCount];
	}
	return true;
}


#line 1204
int AddWindingWithoutOverlap_r( int start, int surfCount, int prevSurfCount, triVerts_t *verts, int auxElemSize, triSurfProps_t *props )
{
	triVerts_t		clipVerts;
	triVerts_t		front;
	triVerts_t		back;
	int				surfIndex;
	int				ptIndex;
	winding_t		*w;
	const float		*normal;
	vec3_t			edge;
	vec3_t			sideNormal;
	float			dist;

	clipVerts = *verts;
	for ( surfIndex = start; surfIndex < prevSurfCount; surfIndex++ )
	{
		w = mergeGlob.surfs[surfIndex]->verts.w;
		normal = mergeGlob.surfs[surfIndex]->props->plane;
		if ( CoplanarWindingsDisjoint( w, clipVerts.w, normal, 0.1f ) )
			continue;
		for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
		{
			Vec3Sub( w->p[(ptIndex + 1) % w->numpoints], w->p[ptIndex], edge );
			Vec3Cross( normal, edge, sideNormal );
			Vec3Normalize( sideNormal );
			dist = Vec3Dot( sideNormal, w->p[ptIndex] );
			ClipTriVertsEpsilon( &clipVerts, auxElemSize, sideNormal, dist, 0.1f, &front, &back );
			if ( back.w )
			{
				if ( front.w )
					surfCount = AddWindingWithoutOverlap_r( start + 1, surfCount, prevSurfCount, &front, auxElemSize, props );
				FreeTriVerts( &clipVerts );
				clipVerts = back;
				if ( ptIndex + 1 == w->numpoints )
				{
					FreeTriVerts( &clipVerts );
					return surfCount;
				}
			}
			else
			{
				if ( front.w )
				{
					FreeTriVerts( &clipVerts );
					clipVerts = front;
					break;
				}
				Error( "code bug: AddWindingWithoutOverlap_r: winding disappeared\n" );
			}
		}
	}

	if ( surfCount == MAX_WINDINGS_PER_CONCAVE_GROUP )
		Error( "MAX_WINDINGS_PER_CONCAVE_GROUP (%i) exceeded\n", MAX_WINDINGS_PER_CONCAVE_GROUP );
	assertMsg( surfCount >= prevSurfCount, va( "%i < %i", surfCount, prevSurfCount ) );
	assertMsg( surfCount <= mergeGlob.surfCount, va( "%i > %i", surfCount, mergeGlob.surfCount ) );
	if ( surfCount != prevSurfCount )
	{
		mergeGlob.surfs[mergeGlob.surfCount] = mergeGlob.surfs[surfCount];
		mergeGlob.surfs[surfCount] = AllocTriSurf( clipVerts.w, clipVerts.auxData, auxElemSize, props );
		mergeGlob.surfCount++;
	}

	mergeGlob.surfs[surfCount]->verts = clipVerts;
	sanityCheck( mergeGlob.surfs[surfCount]->props == props );
	return surfCount + 1;
}

static int CompareTriSurfsForMerge( const void *elem0, const void *elem1 )
{
	const triSurf_t	*surf0;
	const triSurf_t	*surf1;
	int				axis0;
	int				axis1;

	surf0 = *(const triSurf_t **)elem0;
	surf1 = *(const triSurf_t **)elem1;
	Vec3ProjectionCoords( surf0->props->plane, &axis0, &axis1 );
	if ( surf0->mins[axis0] < surf1->mins[axis0] )
		return -1;
	if ( surf0->mins[axis0] > surf1->mins[axis0] )
		return 1;
	if ( surf0->mins[axis1] < surf1->mins[axis1] )
		return -1;
	return surf0->mins[axis1] > surf1->mins[axis1];
}

static void RemoveOverlappingMergeSurfs( int holeMode )
{
	int		first;
	int		surfIndex;
	int		nextIndex;

	if ( !holeMode )
		return;
	first = holeMode == 2;
	for ( surfIndex = first; surfIndex < mergeGlob.surfCount; surfIndex = nextIndex )
	{
		nextIndex = AddWindingWithoutOverlap_r( first, surfIndex, surfIndex, &mergeGlob.surfs[surfIndex]->verts, mergeGlob.surfs[surfIndex]->auxElemSize, mergeGlob.surfs[surfIndex]->props );
		if ( surfIndex == nextIndex )
		{
			mergeGlob.surfs[surfIndex]->verts.w = NULL;
			mergeGlob.surfs[surfIndex]->verts.auxData = NULL;
			FreeTriSurf( mergeGlob.surfs[surfIndex] );
			mergeGlob.surfCount--;
			mergeGlob.surfs[surfIndex] = mergeGlob.surfs[mergeGlob.surfCount];
		}
	}
}

int FindSharedIntWindingRun( const intWinding_t *w0, const intWinding_t *w1, int *start0, int *start1 )
{
	int		maxDupCount;
	int		i0;
	int		i1;
	int		j0;
	int		j1;
	int		dupCount;

	maxDupCount = MinInt( w0->ptCount, w1->ptCount );
	for ( i0 = 0; i0 < w0->ptCount; i0++ )
	{
		for ( i1 = 0; i1 < w1->ptCount; i1++ )
		{
			if ( w0->pts[i0] != w1->pts[i1] )
				continue;
			dupCount = 1;
			if ( !i0 )
			{
				do
				{
					j0 = (w0->ptCount - dupCount) % w0->ptCount;
					j1 = (dupCount + i1) % w1->ptCount;
					if ( w0->pts[j0] != w1->pts[j1] )
						break;
					dupCount++;
				} while ( dupCount < maxDupCount );
				if ( dupCount > 1 )
				{
					i0 = j0;
					i1 = j1;
					if ( dupCount < maxDupCount )
					{
						i0++;
						if ( !i1 )
							i1 = w1->ptCount;
						i1--;
					}
				}
			}
			for ( ; dupCount < maxDupCount; dupCount++ )
			{
				if ( w0->pts[(dupCount + i0) % w0->ptCount] != w1->pts[(w1->ptCount - dupCount + i1) % w1->ptCount] )
					break;
			}
			if ( dupCount == 1 )
				continue;
			*start0 = i0;
			*start1 = i1;
			return dupCount;
		}
	}
	return 0;
}

#line 1418
void RemoveIntWindingRun( intWinding_t *w0, int auxElemSize, int start, int dupCount )
{
	bool	isOpen;
	int		end;
	int		prev;
	int		next;

	isOpen = false;
	if ( w0->pts[start] != w0->pts[(start + dupCount) % w0->ptCount] )
	{
		start++;
		isOpen = true;
		if ( start == w0->ptCount )
			start = 0;
		dupCount -= 2;
	}
	assertMsg( w0->ptCount - dupCount >= 3 || w0->ptCount == dupCount, va( "%i, %i", w0->ptCount, dupCount ) );
	if ( w0->ptCount == dupCount )
		return;

	// remove the run
	end = start + dupCount;
	if ( end != w0->ptCount )
	{
		if ( end > w0->ptCount )
		{
			end -= w0->ptCount;
			start = 0;
		}
		memmove( &w0->pts[start], &w0->pts[end], (w0->ptCount - end) * sizeof( w0->pts[0] ) );
		if ( auxElemSize )
			ShiftAuxData( auxElemSize, w0->auxData, start, end - start, start + w0->ptCount - end );
	}
	w0->ptCount -= dupCount;

	// an open run keeps its end points, so no spike can appear at the seam
	if ( isOpen )
		return;

	// the run was closed on both ends: the points on either side of the gap may
	// now be the same point, so keep removing the resulting two-point spikes
	// until the seam is clean

	prev = (w0->ptCount + start - 1) % w0->ptCount;
	next = (start + 1) % w0->ptCount;
	while ( w0->pts[prev] == w0->pts[next] )
	{
		w0->ptCount -= 2;

		if ( !next )
		{
			// the spike wrapped around the end of the winding
			start = 0;
		}
		else if ( start == w0->ptCount )
		{
			// the spike was the last two points
			start = prev;
		}
		else
		{
			memmove( &w0->pts[start], &w0->pts[start + 2], (w0->ptCount - start) * sizeof( w0->pts[0] ) );
			if ( auxElemSize )
				memmove( (byte *)w0->auxData + start * auxElemSize, (byte *)w0->auxData + (start + 2) * auxElemSize, (w0->ptCount - start) * auxElemSize );

			if ( start < prev )
				start = prev - 2;
			else
				start = prev;
		}

		assert( w0->ptCount >= 3 );
		prev = (w0->ptCount + start - 1) % w0->ptCount;
		next = (start + 1) % w0->ptCount;
	}
}

void ShiftAuxData( int auxElemSize, void *auxData, int start, int shift, int end )
{
	memmove( (byte *)auxData + start * auxElemSize, (byte *)auxData + (start + shift) * auxElemSize, (end - start) * auxElemSize );
}

#line 1499
intWinding_t *MergeIntWindings( intWinding_t *w0, intWinding_t *w1, int auxElemSize, int surfIndex0, int surfIndex1, int start0, int start1, int dupCount )
{
	intWinding_t	*w;
	int				i;
	int				ptIndex;

	w = AllocIntWinding( w1->ptCount - 2 * dupCount + w0->ptCount + 2, auxElemSize );
	w->ptCount = 0;
	sanityCheck( dupCount > 1 );
	sanityCheck( w0->ptCount > 1 );

	for ( i = dupCount - 1; i < w0->ptCount; i++ )
	{
		ptIndex = (i + start0) % w0->ptCount;
		w->pts[w->ptCount] = w0->pts[ptIndex];
		if ( auxElemSize )
			CopyAuxData( auxElemSize, w0->auxData, ptIndex, 1, w->auxData, w->ptCount );
		w->ptCount++;
	}
	sanityCheck( w->ptCount );
	for ( i = 0; i <= w1->ptCount - dupCount; i++ )
	{
		if ( w1->pts[(i + start1) % w1->ptCount] != w->pts[w->ptCount - 1] )
			break;
	}
	for ( ; i <= w1->ptCount - dupCount; i++ )
	{
		ptIndex = (i + start1) % w1->ptCount;
		w->pts[w->ptCount] = w1->pts[ptIndex];
		if ( auxElemSize )
			CopyAuxData( auxElemSize, w1->auxData, ptIndex, 1, w->auxData, w->ptCount );
		w->ptCount++;
	}
	while ( w->pts[w->ptCount - 1] == w->pts[0] )
		w->ptCount--;
	return w;
}

#line 1541
int MergeTriSurfGroup( int holeMode, triSurf_t *baseSurf, int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ), int unknown )
{
	intWinding_t	*windings[MAX_WINDINGS_PER_CONCAVE_GROUP];
	intWinding_t	*baseWinding;
	int				surfIndex;

	assertWithInt( mergeGlob.surfCount >= 1, mergeGlob.surfCount );
	RemoveOverlappingMergeSurfs( holeMode );
	if ( mergeGlob.surfCount == 1 && !baseSurf )
		return 1;
	if ( holeMode == 2 )
		qsort( mergeGlob.surfs + 1, mergeGlob.surfCount - 1, sizeof( mergeGlob.surfs[0] ), CompareTriSurfsForMerge );
	else
		qsort( mergeGlob.surfs, mergeGlob.surfCount, sizeof( mergeGlob.surfs[0] ), CompareTriSurfsForMerge );
	FixTJunctions( mergeGlob.surfs, mergeGlob.surfCount, baseSurf );
	BuildIntWindings( windings, baseSurf ? baseSurf->verts.w->numpoints : 0 );
	if ( baseSurf )
		baseWinding = IntWindingFromTriVerts( &baseSurf->verts, baseSurf->auxElemSize );
	else
		baseWinding = NULL;
	if ( !baseSurf || baseWinding )
		mergeGlob.surfCount = mergeCallback( mergeGlob.surfs, windings, mergeGlob.surfCount, mergeGlob.surfs[0]->auxElemSize, baseSurf, baseWinding, unknown );
	for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
	{
		IntWindingToTriVerts( windings[surfIndex], &mergeGlob.surfs[surfIndex]->verts );
		FreeIntWinding( windings[surfIndex] );
	}
	if ( baseSurf && baseWinding )
	{
		IntWindingToTriVerts( baseWinding, &baseSurf->verts );
		FreeIntWinding( baseWinding );
	}
	FreeVertMap();
	return mergeGlob.surfCount;
}

#line 1604
void FlushMergeSurfsToVisGroup( triSurf_t **visGroupList )
{
	int			surfIndex;
	triSurf_t	*surf;

	assert( visGroupList );
	for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
	{
		surf = mergeGlob.surfs[surfIndex];
		surf->visGroupNext = *visGroupList;
		if ( surf->visGroupNext )
			surf->visGroupNext->visGroupPrev = surf;
		*visGroupList = surf;
	}
	ClearMergeSurfs();
}

void ClearMergeSurfs( void )
{
	mergeGlob.surfCount = 0;
}

bool HaveMergeSurfs( void )
{
	return mergeGlob.surfCount > 0;
}

#line 1636
void PushMergeSurfFront( triSurf_t *surf, triSurf_t **listHead )
{
	assert( surf );
	if ( mergeGlob.surfCount == mergeGlob.surfLimit )
		Error( "more than %i windings\n", mergeGlob.surfLimit );
	UnlinkTriSurf( surf, listHead );
	mergeGlob.surfs[mergeGlob.surfCount] = mergeGlob.surfs[0];
	mergeGlob.surfs[0] = surf;
	mergeGlob.surfCount++;
}

#line 1650
void AddMergeSurf( triSurf_t *surf, triSurf_t **listHead )
{
	assert( surf );
	if ( mergeGlob.surfCount == mergeGlob.surfLimit )
		Error( "more than %i windings\n", mergeGlob.surfLimit );
	UnlinkTriSurf( surf, listHead );
	mergeGlob.surfs[mergeGlob.surfCount] = surf;
	mergeGlob.surfCount++;
}

int GetMergeSurfCount( void )
{
	return mergeGlob.surfCount;
}

#line 1669
void PopMergeSurfs( int mark )
{
	assertMsg( mark <= mergeGlob.surfCount, va( "%i %i", mark, mergeGlob.surfCount ) );
	while ( mergeGlob.surfCount > mark )
	{
		mergeGlob.surfCount--;
		FreeTriSurf( mergeGlob.surfs[mergeGlob.surfCount] );
	}
}

#line 1680
static void AddGroupableMergeSurf( triSurf_t *surf )
{
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_MERGE_CHECK_COUNT );
	if ( surf->transient.checkCount == mergeGlob.checkCount )
		return;
	surf->transient.checkCount = mergeGlob.checkCount;
	if ( mergeGlob.GroupableCallback( mergeGlob.surfs[0], surf ) )
		AddMergeSurf( surf, mergeGlob.listHead );
}

#line 1693
static void CollectMergeGroup( triSurf_t *surf )
{
	int		surfIndex;

	assert( mergeGlob.GroupableCallback );
	assert( mergeGlob.surfs );

	mergeGlob.checkCount++;
	mergeGlob.surfs[0] = surf;
	mergeGlob.surfCount = 1;
	UnlinkTriSurf( surf, mergeGlob.listHead );

	for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
	{
		mergeGlob.checkSurf = mergeGlob.surfs[surfIndex];
		sanityCheck( mergeGlob.checkSurf );
		ForEachTriSurfInBounds( mergeGlob.checkSurf->mins, mergeGlob.checkSurf->maxs, AddGroupableMergeSurf );
	}
}

#line 1714
static void AddGroupableMergeSurfCopy( triSurf_t *surf )
{
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_MERGE_CHECK_COUNT );
	if ( surf->transient.checkCount == mergeGlob.checkCount )
		return;
	surf->transient.checkCount = mergeGlob.checkCount;
	if ( mergeGlob.GroupableCallback( mergeGlob.checkSurf, surf ) )
	{
		if ( mergeGlob.surfCount == mergeGlob.surfLimit )
			Error( "more than %i windings\n", mergeGlob.surfLimit );
		mergeGlob.surfs[mergeGlob.surfCount] = CopyTriSurf( surf );
		mergeGlob.surfCount++;
	}
}

#line 1729
void CollectMergeGroupCopies( triSurf_t *surf )
{
	int		surfIndex;

	assert( mergeGlob.GroupableCallback );
	assert( mergeGlob.surfs );

	mergeGlob.checkCount++;
	mergeGlob.surfCount = 0;

	for ( surfIndex = -1; ; surf = mergeGlob.surfs[surfIndex] )
	{
		mergeGlob.checkSurf = surf;

		sanityCheck( mergeGlob.checkSurf );
		ForEachTriSurfInBounds( mergeGlob.checkSurf->mins, mergeGlob.checkSurf->maxs, AddGroupableMergeSurfCopy );
		if ( ++surfIndex == mergeGlob.surfCount )
			break;
	}
}

/*
 * Dead-code reconstruction (not original source)
 * Read-only margin for expanding surface bounds. Original tools retain its
 * three components, and a related tool passes the vector to these bounds
 * operations. Component reads may become scalar constants.
 * The declaration's file scope is inferred.
 */
static const vec3_t epsilonVec = { 0.01f, 0.01f, 0.01f };

void BuildMergeGridTree( triSurf_t *list, const vec3_t mins, const vec3_t maxs )
{
	triSurf_t	*surf;

	BuildGridTree( mins, maxs );
	for ( surf = list; surf; surf = surf->visGroupNext )
	{
		WindingBounds( surf->verts.w, surf->mins, surf->maxs );
		Vec3Sub( surf->mins, epsilonVec, surf->mins );
		Vec3Add( surf->maxs, epsilonVec, surf->maxs );
		LinkTriSurfIntoGridTree( surf );
	}
	SetTJuncEpsilon( 0.1f );
	SetTJuncUseGrid( false );
}

#line 1782
void MergeTriSurfListIntoConcave( triSurf_t **visGroupList, const vec3_t mins, const vec3_t maxs, tree_t *tree, int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) )
{
	triSurf_t	*mergedList;
	triSurf_t	*surf;
	int			surfIndex;

	assert( visGroupList );
	if ( !*visGroupList )
		return;

	BuildMergeGridTree( *visGroupList, mins, maxs );

	//
	// Each pass takes the first surface still in the list and collects every
	// surface that can be merged with it; CollectMergeGroup unlinks all of them
	// from the list.  The group is merged into as few concave windings as
	// possible and the results are moved to mergedList, so the list shrinks
	// with every pass until it is empty.
	//
	mergedList = NULL;
	mergeGlob.listHead = visGroupList;
	for ( surf = *visGroupList; surf; surf = *mergeGlob.listHead )
	{
		CollectMergeGroup( surf );
		MergeTriSurfGroup( mergeGlob.holeMode, NULL, mergeCallback, 0 );

		for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
		{
			surf = mergeGlob.surfs[surfIndex];

			// the merged outline can enclose areas no source surface covered;
			// split them off as holes (holes inside solid space are dropped)
			FindTriSurfHoles( surf, tree, 0 );

			// nothing usable left after removing collinear points
			if ( !SimplifyMergedTriSurf( surf, 0.1f ) )
			{
				FreeTriSurf( surf );
				continue;
			}

			surf->visGroupNext = mergedList;
			surf->visGroupPrev = NULL;
			if ( mergedList )
				mergedList->visGroupPrev = surf;
			mergedList = surf;

			sanityCheckWithInt( surf->holeCount >= 0 && surf->holeCount <= MAX_TRISURF_HOLES, surf->holeCount );
			sanityCheckWithInt( (surf->holeCount == 0) == (surf->holes == 0), surf->holeCount );
		}
	}
	*visGroupList = mergedList;
	mergeGlob.listHead = NULL;
}

void MergeCopiesIntoTriSurfList( triSurf_t **listHead, const vec3_t mins, const vec3_t maxs, bool (*SkipCallback)( triSurf_t *surf ), int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) )
{
	triSurf_t	*surf;
	triSurf_t	*next;
	int			ptCount;
	int			surfIndex;

	BuildMergeGridTree( *listHead, mins, maxs );
	for ( surf = *listHead; surf; surf = next )
	{
		next = surf->visGroupNext;
		if ( SkipCallback( surf ) )
			continue;
		CollectMergeGroupCopies( surf );
		if ( !mergeGlob.surfCount )
			continue;
		ptCount = surf->verts.w->numpoints;
		MergeTriSurfGroup( mergeGlob.holeMode, surf, mergeCallback, 0 );
		if ( surf->verts.w->numpoints != ptCount && !SimplifyMergedTriSurf( surf, 0.1f ) )
		{
			UnlinkTriSurf( surf, listHead );
			FreeTriSurf( surf );
		}
		for ( surfIndex = 0; surfIndex < mergeGlob.surfCount; surfIndex++ )
			FreeTriSurf( mergeGlob.surfs[surfIndex] );
	}
}

#line 1878
void BeginConcaveMerge( int surfLimit, bool (*GroupableCallback)( const triSurf_t *surf0, const triSurf_t *surf1 ), int holeMode )
{
	assert( mergeGlob.GroupableCallback == NULL );
	assert( mergeGlob.surfs == NULL );
	mergeGlob.GroupableCallback = GroupableCallback;
	mergeGlob.holeMode = holeMode;
	mergeGlob.surfLimit = surfLimit;
	mergeGlob.surfs = new triSurf_t *[surfLimit];
	if ( !mergeGlob.surfs )
		Error( "Couldn't allocate memory for merging up to %i windings\n", surfLimit );
}

#line 1894
void EndConcaveMerge( void )
{
	assert( mergeGlob.surfs != NULL );
	delete[] mergeGlob.surfs;
	mergeGlob.surfs = NULL;
	mergeGlob.GroupableCallback = NULL;
}
