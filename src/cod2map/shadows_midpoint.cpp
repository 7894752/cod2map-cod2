#pragma optimize( "y", on )
#include <math.h>
#pragma optimize( "", on )
#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include <float.h>
#include "aabbtree.h"
#include "../src/universal/assertive.h"
#include "../common/q_shared.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "tris.h"
#include "tris_auxdata.h"

#line 14
// shadows_midpoint.cpp: builds the "midpoint" shadow casters: every shadow caster triangle is clipped against the
// occluder volumes of the triangles in front of it (as seen from the light), the surviving fragments are merged
// into concave windings, their notches are plugged, t-junctions fixed and the result is triangulated again.
// Names are guessed unless an assert or error text names them (shadowMidGlob.triCount / fragments / occluders,
// occluderWinding, side, stepCount, notchArea, bestNotchArea, ptsBase, baseWinding, dupCount, lightPosition,
// spotlightDirection, pt, projected, corners, usage, SHADOWTRI_USE_NEVER, pts[].xyz, caster, receiverPts,
// receiverPtCount, occluder->sidePlanes, from, to, result, fragment, flange, sidePlanes, SHADOW_FLANGE_DIST,
// SHADOW_CASTER_TRIS_LIMIT).

#define	SHADOW_CASTER_TRIS_LIMIT	0x80000
#define	SHADOW_FLANGE_DIST			2.0f
#define	MAX_SHADOW_OCCLUDERS		0x4000

enum
{
	SHADOWTRI_USE_NEVER,
	SHADOWTRI_USE_ALWAYS,
	SHADOWTRI_USE_FRONT_ONLY
};

struct ShadowMidTri
{
	vec4_t				plane;
	byte				backFacing;
	vec3_t				mins;
	vec3_t				maxs;
	vec3_t				pts[3];
};

struct ShadowMidNode
{
	vec3_t				mins;
	vec3_t				maxs;
	int					triCount;
	ShadowMidTri		*tris;
	int					childCount;
	ShadowMidNode		*children;
};

struct ShadowOccluder
{
	ShadowMidTri		*caster;
	float				area;
	bool				active;
	winding_t			*w;
	vec4_t				sidePlanes[4];
};

struct ShadowPoint
{
	vec3_t				xyz;
	vec3_t				projected;
	byte				edgeFlags[2];
};

static struct
{
	vec3_t				mins;
	vec3_t				maxs;
	int					triCount;
	ShadowMidTri		*tris;
	vec3_t				projMins;
	vec3_t				projMaxs;
	triSurf_t			*fragments;
	ShadowMidNode		*nodes;
	ShadowMidTri		*caster;
	ShadowOccluder		*occluders;
	int					occluderCount;
	bool				isSpotlight;
	vec4_t				lightPosition;
	vec3_t				lightOrigin;
	vec3_t				lightDir;
	float				lightToClip[4][4];
	float				clipToLight[4][4];
	float				clipToLightTranspose[4][4];
	// Dead-code reconstruction (not original source): retail shadowMidGlob is 0x13C bytes (its first assert flag
	// follows at 0x0151BDD4); no retail instruction uses the last 4 bytes; see notes/LEAD_STORAGE_20261203.md
	int					unused;
} shadowMidGlob;

extern "C" void SnapWindingToPlane( winding_t *w, const vec3_t normal, vec_t dist );
extern "C" void CheckWindingPlane( winding_t *w, vec3_t normal, vec_t dist );
extern "C" qboolean PointsInFrontOfPlane( vec3_t *points, int pointCount, const vec3_t normal, vec_t dist, vec_t epsilon );
extern "C" void RemoveDuplicatePoints( winding_t *w, vec_t epsilon );
extern "C" vec_t WindingAreaWithKnownNormal( const winding_t *w, const vec3_t normal );
void SetTrisTransientMode( int mode, qboolean keepTransients );
void TetherTriSurfHoles( triSurf_t *surf, bool isSelected );
void TesselateTriSurf( triSurf_t *surf, int cellIndex, int cullGroupIndex, void (*emitTri)( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex ) );
void AddShadowTri( const vec3_t xyz[3] );
triSurfProps_t *AllocShadowCasterTriSurfProps( winding_t *w );
void FreeTriSurfProps( void );
void AllocGridTree( void );
void FreeGridTree( void );
void ResetTJunc( void );
void AddTriSurfTJuncEdges( triSurf_t *surf );
void FixTriSurfTJunctions( triSurf_t *surf );
int *MergeCloseVerts( const float *baseVert, int coordCount, unsigned int vertStride, int vertCount, float epsilon );
void SnapMergedVerts( float *baseVert, unsigned int vertStride, int vertCount, int originalVertCount, const int *vertRemap );
int SnapWindingToMergedVerts( int firstVertIndex, int pointCount, const int *vertRemap, int *snappedWinding, void *auxData, int auxElemSize );
void FreeMergedVerts( int *vertRemap );
void BeginConcaveMerge( int surfLimit, bool (*GroupableCallback)( const triSurf_t *surf0, const triSurf_t *surf1 ), int holeMode );
void EndConcaveMerge( void );

void SnapShadowFragmentsToPlanes( void )
{
	triSurf_t	*fragment;

	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
	{
		SnapWindingToPlane( fragment->verts.w, fragment->props->plane, fragment->props->plane[3] );
		for ( int holeIndex = 0; holeIndex < fragment->holeCount; holeIndex++ )
			SnapWindingToPlane( fragment->holes[holeIndex].w, fragment->props->plane, fragment->props->plane[3] );
	}
}

#line 151
void BeginShadowMidpoint( void )
{
	sanityCheck( shadowMidGlob.triCount == 0 );
	shadowMidGlob.tris = new ShadowMidTri[SHADOW_CASTER_TRIS_LIMIT];

	sanityCheck( shadowMidGlob.fragments == NULL );
}

#line 160
void EndShadowMidpoint( void )
{
	delete[] shadowMidGlob.tris;
	shadowMidGlob.tris = NULL;
	shadowMidGlob.triCount = 0;

	sanityCheck( shadowMidGlob.fragments == NULL );

	delete[] shadowMidGlob.nodes;
	shadowMidGlob.nodes = NULL;
}

static void MakeShadowLightAxes( vec3_t axes[3] )
{
	Vec3Negate( shadowMidGlob.lightDir, axes[2] );
	PerpendicularVector( axes[2], axes[0] );
	Vec3Cross( axes[2], axes[0], axes[1] );
}

void BuildShadowLightMatrix( void )
{
	vec3_t	axes[3];
	float	lightView[4][4];
	float	projection[4][4];

	MakeShadowLightAxes( axes );
	Vec3Copy( axes[0], lightView[0] );
	lightView[0][3] = -Vec3Dot( shadowMidGlob.lightOrigin, axes[0] );
	Vec3Copy( axes[1], lightView[1] );
	lightView[1][3] = -Vec3Dot( shadowMidGlob.lightOrigin, axes[1] );
	Vec3Copy( axes[2], lightView[2] );
	lightView[2][3] = -Vec3Dot( shadowMidGlob.lightOrigin, axes[2] );
	Vec4Set( lightView[3], 0.0f, 0.0f, 0.0f, 1.0f );
	if ( shadowMidGlob.isSpotlight )
		InfinitePerspectiveMatrix( projection, 90.0f, 90.0f, 1.0f );
	else
		MatrixIdentity44( projection );
	MatrixMultiply44( lightView, projection, shadowMidGlob.lightToClip );
	MatrixInverse44( shadowMidGlob.lightToClip[0], shadowMidGlob.clipToLight[0] );
	MatrixTranspose44( shadowMidGlob.clipToLight, shadowMidGlob.clipToLightTranspose );
}

#line 199
void SetShadowLight( const vec4_t lightPosition, const vec3_t spotlightDirection )
{
	assert( lightPosition );
	assertWithFloat( lightPosition[3] == 0 || lightPosition[3] == 1, lightPosition[3] );
	Vec4Copy( lightPosition, shadowMidGlob.lightPosition );
	if ( lightPosition[3] == 0 )
	{
		shadowMidGlob.isSpotlight = false;
		Vec3Scale( lightPosition, 227016.7f, shadowMidGlob.lightOrigin );
		Vec3Copy( lightPosition, shadowMidGlob.lightDir );
	}
	else
	{
#line 213
		assert( spotlightDirection );
		shadowMidGlob.isSpotlight = true;
		Vec3Copy( lightPosition, shadowMidGlob.lightOrigin );
		Vec3Copy( spotlightDirection, shadowMidGlob.lightDir );
	}
	BuildShadowLightMatrix();
	BeginShadowMidpoint();
}

#line 224
static void ProjectShadowPoint( const vec3_t pt, vec4_t projected )
{
	assert( pt );
	assert( projected );
	assert( pt != projected );

	projected[0] = Vec3Dot( pt, shadowMidGlob.lightToClip[0] ) + shadowMidGlob.lightToClip[0][3];
	projected[1] = Vec3Dot( pt, shadowMidGlob.lightToClip[1] ) + shadowMidGlob.lightToClip[1][3];
	projected[2] = Vec3Dot( pt, shadowMidGlob.lightToClip[2] ) + shadowMidGlob.lightToClip[2][3];
	projected[3] = Vec3Dot( pt, shadowMidGlob.lightToClip[3] ) + shadowMidGlob.lightToClip[3][3];
}

static void CalcShadowTriBounds( ShadowMidTri *tri )
{
	vec4_t	projected;
	vec3_t	pt;

	ClearBounds( tri->mins, tri->maxs );
	for ( int ptIndex = 0; ptIndex < 3; ptIndex++ )
	{
		ProjectShadowPoint( tri->pts[ptIndex], projected );
		Vec3Scale( projected, 1.0f / projected[3], pt );
		AddPointToBounds( pt, tri->mins, tri->maxs );
	}
}

#line 253
void AddShadowCasterTri( int usage, const vec3_t *corners )
{
	vec4_t			plane;
	bool			backFacing;

#line 260
	assert( corners );
	assert( usage != SHADOWTRI_USE_NEVER );
	if ( !PlaneFromPoints( plane, corners[0], corners[1], corners[2] ) )
		return;
	float			dist = Vec3Dot( shadowMidGlob.lightPosition, plane ) - shadowMidGlob.lightPosition[3] * plane[3];
	if ( dist < -0.001f )
	{
		backFacing = true;
		if ( usage == SHADOWTRI_USE_FRONT_ONLY )
			return;
	}
	else if ( dist > 0.001f )
		backFacing = false;
	else
		return;
	if ( shadowMidGlob.triCount == SHADOW_CASTER_TRIS_LIMIT )
		Error( "SHADOW_CASTER_TRIS_LIMIT (%i) exceeded\n", SHADOW_CASTER_TRIS_LIMIT );
	ShadowMidTri	*tri = &shadowMidGlob.tris[shadowMidGlob.triCount];
	Vec4Copy( plane, tri->plane );
	tri->backFacing = backFacing;
	memcpy( tri->pts, corners, sizeof( tri->pts ) );
	CalcShadowTriBounds( tri );
	if ( tri->maxs[2] <= 0 )
		return;
	shadowMidGlob.triCount++;
}

#line 298
static triSurf_t *AddShadowFragment( winding_t *w, ShadowPoint *pts, triSurfProps_t *props )
{
	vec3_t		mins;
	vec3_t		maxs;

#line 305
	assert( w );
	assertWithInt( w->numpoints >= 3, w->numpoints );

	if ( !props )
		props = AllocShadowCasterTriSurfProps( w );
	triSurf_t	*surf = AddTriSurfToList( w, pts, sizeof( *pts ), props, &shadowMidGlob.fragments );

	ClearBounds( mins, maxs );
	for ( int ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		sanityCheck( Vec3Compare( w->p[ptIndex], pts[ptIndex].xyz ) );
		AddPointToBounds( pts[ptIndex].xyz, shadowMidGlob.mins, shadowMidGlob.maxs );
		AddPointToBounds( pts[ptIndex].projected, mins, maxs );
	}
	ExpandBounds( mins, maxs, shadowMidGlob.projMins, shadowMidGlob.projMaxs );
	return surf;
}

static void GetShadowLightDir( vec3_t dir, const vec3_t pt )
{
	if ( shadowMidGlob.isSpotlight )
		Vec3Sub( shadowMidGlob.lightOrigin, pt, dir );
	else
		Vec3Copy( shadowMidGlob.lightDir, dir );
}

static bool BuildShadowSidePlane( const vec3_t p0, const vec3_t p1, vec4_t plane, byte backFacing )
{
	vec3_t	edge;
	vec3_t	lightDir;

	Vec3Sub( p1, p0, edge );
	GetShadowLightDir( lightDir, p0 );
	Vec3Cross( lightDir, edge, plane );
	if ( Vec3Normalize( plane ) == 0 )
		return false;
	if ( backFacing == true )
		Vec3Negate( plane, plane );
	plane[3] = Vec3Dot( plane, p0 );
	return true;
}

static int WindingOnOccluderSides( const vec4_t *sidePlanes, winding_t *w, const winding_t *occluderWinding, int *side )
{
	int result;
	for ( int planeIndex = 0; planeIndex < occluderWinding->numpoints; planeIndex++ )
	{
		side[planeIndex] = WindingOnPlaneSide( w, (float *)sidePlanes[planeIndex], sidePlanes[planeIndex][3] );
		if ( side[planeIndex] == SIDE_FRONT )
		{
			result = SIDE_FRONT;
			goto finished;
		}
	}
	result = SIDE_CROSS;
finished:
	return result;
}

static winding_t *WindingFromShadowTri( const ShadowMidTri *tri )
{
	winding_t	*w = AllocWinding( 3 );
	w->numpoints = 3;
	memcpy( w->p, tri->pts, sizeof( tri->pts ) );
	return w;
}

#line 380
void ClipWindingToOccluders_r( winding_t *w, byte backFacing, void (*unoccludedCallback)( winding_t *w ), void (*occludedCallback)( winding_t *w ), int occluderIndex )
{
	int				side[4];

	for ( ;; )
	{
		if ( occluderIndex < shadowMidGlob.occluderCount && shadowMidGlob.occluders[occluderIndex].caster->backFacing != backFacing )
		{
			occluderIndex++;
			continue;
		}
		if ( occluderIndex == shadowMidGlob.occluderCount )
		{
			unoccludedCallback( w );
			return;
		}
		ShadowOccluder	*occluder = &shadowMidGlob.occluders[occluderIndex];
		occluder->active = false;
		winding_t		*occluderWinding = occluder->w;
#line 404
		sanityCheckWithInt( occluderWinding->numpoints >= 3 && occluderWinding->numpoints <= ARRAY_COUNT( side ), occluderWinding->numpoints );
		if ( WindingOnOccluderSides( occluder->sidePlanes, w, occluderWinding, side ) != SIDE_FRONT )
		{
			for ( int planeIndex = 0; planeIndex < occluderWinding->numpoints; planeIndex++ )
			{
				if ( side[planeIndex] == SIDE_BACK )
					continue;
				winding_t *front, *back;
				ClipWindingEpsilon( w, occluder->sidePlanes[planeIndex], occluder->sidePlanes[planeIndex][3], 0.1f, &front, &back, qfalse );
				FreeWinding( w );
				if ( front )
					ClipWindingToOccluders_r( front, backFacing, unoccludedCallback, occludedCallback, occluderIndex + 1 );
				w = back;
				if ( !w )
					return;
			}
			if ( occludedCallback )
			{
				occludedCallback( w );
				return;
			}
			occluder->active = true;
		}
		occluderIndex++;
	}
}

#line 438
static float ShadowRayPlaneDist( const vec3_t dir, const vec3_t start, const vec4_t plane )
{
	float	dot = Vec3Dot( dir, plane );
#line 443
	assert( dot != 0 );
	return (plane[3] - Vec3Dot( start, plane )) / dot;
}

ShadowPoint *BuildShadowPoints( const winding_t *w )
{
	ShadowPoint	*pts = new ShadowPoint[w->numpoints];
	for ( int ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		Vec3Copy( w->p[ptIndex], pts[ptIndex].xyz );
		ProjectShadowPoint( pts[ptIndex].xyz, pts[ptIndex].projected );
		pts[ptIndex].edgeFlags[0] = true;
		pts[ptIndex].edgeFlags[1] = true;
	}
	return pts;
}

#line 470
void AddUnoccludedShadowFragment( winding_t *w )
{
	float			distSum[MAX_SHADOW_OCCLUDERS];
	float			distMax[MAX_SHADOW_OCCLUDERS];
	bool			candidate[MAX_SHADOW_OCCLUDERS];
	vec3_t			dir;
	int				occluderIndex;
	int				ptIndex;

#line 484
	assert( w );
	assert( shadowMidGlob.occluders );

	for ( occluderIndex = 0; occluderIndex < shadowMidGlob.occluderCount; occluderIndex++ )
	{
		distSum[occluderIndex] = distMax[occluderIndex] = 0;
		candidate[occluderIndex] = !shadowMidGlob.occluders[occluderIndex].caster->backFacing && shadowMidGlob.occluders[occluderIndex].active;
	}
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		GetShadowLightDir( dir, w->p[ptIndex] );
		Vec3Normalize( dir );
		for ( occluderIndex = 0; occluderIndex < shadowMidGlob.occluderCount; occluderIndex++ )
		{
			if ( !candidate[occluderIndex] )
				continue;
			float dist = ShadowRayPlaneDist( dir, w->p[ptIndex], shadowMidGlob.occluders[occluderIndex].caster->plane );
			if ( dist < -0.1f )
			{
				candidate[occluderIndex] = false;
				continue;
			}
			distSum[occluderIndex] += dist;
			if ( dist > distMax[occluderIndex] )
				distMax[occluderIndex] = dist;
		}
	}
	ShadowOccluder	*bestOccluder = NULL;
	float			bestDistMax = 0;
	float			bestDistSum = 0;
	for ( occluderIndex = 0; occluderIndex < shadowMidGlob.occluderCount; occluderIndex++ )
	{
		if ( !candidate[occluderIndex] )
			continue;
		if ( distMax[occluderIndex] + 0.001f < bestDistMax )
			continue;
		if ( distMax[occluderIndex] - 0.001f < bestDistMax && bestDistSum > distSum[occluderIndex] )
			continue;
		bestDistMax = distMax[occluderIndex];
		bestDistSum = distSum[occluderIndex];
		bestOccluder = &shadowMidGlob.occluders[occluderIndex];
	}
	if ( bestOccluder )
	{
		for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
		{
			GetShadowLightDir( dir, w->p[ptIndex] );
			Vec3Normalize( dir );
			float dist = ShadowRayPlaneDist( dir, w->p[ptIndex], bestOccluder->caster->plane ) * 0.5f;
			Vec3Mad( w->p[ptIndex], dist, dir, w->p[ptIndex] );
		}
	}
	AddShadowFragment( w, BuildShadowPoints( w ), NULL );
}

void ClipFragmentToBackOccluders( winding_t *w )
{
	ClipWindingToOccluders_r( w, false, AddUnoccludedShadowFragment, NULL, 0 );
}

static void ClipShadowCasterTri( ShadowMidTri *tri )
{
	shadowMidGlob.caster = tri;
	ClipWindingToOccluders_r( WindingFromShadowTri( tri ), true, ClipFragmentToBackOccluders, FreeWinding, 0 );
}

struct ShadowQuery
{
	vec4_t				plane;
	int					ptCount;
	vec3_t				*pts;
	vec3_t				mins;
	vec3_t				maxs;
};

static byte BoundsOverlapOpen( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1 )
{
	if ( mins0[0] >= maxs1[0] || maxs0[0] <= mins1[0] || mins0[1] >= maxs1[1] || maxs0[1] <= mins1[1] || mins0[2] >= maxs1[2] )
		return false;
	return true;
}

static int CompareOccluders( const void *a, const void *b )
{
	const ShadowOccluder	*occluder0 = (const ShadowOccluder *)a;
	const ShadowOccluder	*occluder1 = (const ShadowOccluder *)b;
	if ( int result = occluder0->caster->backFacing != occluder1->caster->backFacing )
		return result;
	float					delta = occluder0->area - occluder1->area;
	if ( delta < 0 )
		return -1;
	return delta > 0;
}

#line 585
static bool BuildOccluder( vec3_t *receiverPts, int receiverPtCount, ShadowMidTri *caster, winding_t *w, ShadowOccluder *occluder )
{
	float	minDist;
	float	maxDist;

#line 591
	assert( caster );
	assert( receiverPts );
	assertWithInt( receiverPtCount >= 3, receiverPtCount );
	assert( receiverPts != caster->pts );
	assert( w );
	assert( occluder );

	occluder->caster = caster;
	occluder->w = w;
	assert( w->numpoints <= ARRAY_COUNT( occluder->sidePlanes ) );
	for ( int ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		BuildShadowSidePlane( w->p[ptIndex], w->p[(ptIndex + 1) % w->numpoints], occluder->sidePlanes[ptIndex], caster->backFacing );
		WindingDistanceBounds( w, occluder->sidePlanes[ptIndex], occluder->sidePlanes[ptIndex][3], &minDist, &maxDist );

		assertMsg( maxDist <= ON_EPSILON || minDist < -maxDist, va( "%g, %g", minDist, maxDist ) );
		if ( PointsInFrontOfPlane( receiverPts, receiverPtCount, occluder->sidePlanes[ptIndex], occluder->sidePlanes[ptIndex][3], 0.1f ) )
		{
			FreeWinding( w );
			return false;
		}
	}
	occluder->area = WindingAreaWithKnownNormal( w, caster->plane );
	return true;
}

static void FreeOccluderWindings( int occluderCount, ShadowOccluder *occluders )
{
	for ( int occluderIndex = 0; occluderIndex < occluderCount; occluderIndex++ )
		FreeWinding( occluders[occluderIndex].w );
}

int FindOccluders_r( const ShadowMidNode *node, const ShadowQuery *query, int occluderCount, int maxOccluders, ShadowOccluder *occluders )
{
	if ( !BoundsOverlapOpen( node->mins, node->maxs, query->mins, query->maxs ) )
		return occluderCount;
	if ( node->childCount )
	{
		for ( int childIndex = 0; childIndex < node->childCount; childIndex++ )
			occluderCount = FindOccluders_r( &node->children[childIndex], query, occluderCount, maxOccluders, occluders );
		return occluderCount;
	}
	for ( int triIndex = 0; triIndex < node->triCount; triIndex++ )
	{
		if ( !BoundsOverlapOpen( node->tris[triIndex].mins, node->tris[triIndex].maxs, query->mins, query->maxs ) )
			continue;
		winding_t		*w = WindingFromShadowTri( &node->tris[triIndex] );
		ChopWindingInPlace( &w, (float *)query->plane, query->plane[3], 0.1f );
		if ( !w )
			continue;
		RemoveDuplicatePoints( w, 0.1f );
		if ( w->numpoints < 3 )
		{
			FreeWinding( w );
			continue;
		}
		if ( occluderCount == maxOccluders )
			Error( "More than %i potential occluders to a shadow casting poly", maxOccluders );
		if ( BuildOccluder( query->pts, query->ptCount, &node->tris[triIndex], w, &occluders[occluderCount] ) )
			occluderCount++;
	}
	return occluderCount;
}

static int FindSortedOccluders( const ShadowQuery *query, int maxOccluders, ShadowOccluder *occluders )
{
	int		occluderCount = FindOccluders_r( shadowMidGlob.nodes, query, 0, maxOccluders, occluders );
	qsort( occluders, occluderCount, sizeof( *occluders ), CompareOccluders );
	return occluderCount;
}

static int FindOccludersForTri( ShadowMidTri *tri, ShadowOccluder *occluders, int maxOccluders )
{
	ShadowQuery		query;

	Vec4Negate( tri->plane, query.plane );
	query.ptCount = 3;
	query.pts = tri->pts;
	Vec3Copy( tri->mins, query.mins );
	Vec3Copy( tri->maxs, query.maxs );
	return FindSortedOccluders( &query, maxOccluders, occluders );
}

void FindMinimalShadowCasters( void )
{
	ShadowOccluder	occluders[MAX_SHADOW_OCCLUDERS];

	printf( "finding minimal shadow casting tris...\n" );
	ClearBounds( shadowMidGlob.mins, shadowMidGlob.maxs );
	ClearBounds( shadowMidGlob.projMins, shadowMidGlob.projMaxs );
	shadowMidGlob.occluders = occluders;
	for ( int triIndex = 0; triIndex < shadowMidGlob.triCount; triIndex++ )
	{
		ShadowMidTri	*tri = &shadowMidGlob.tris[triIndex];
		if ( tri->backFacing != true )
			continue;
		shadowMidGlob.occluderCount = FindOccludersForTri( tri, occluders, MAX_SHADOW_OCCLUDERS );
		ClipShadowCasterTri( tri );
		FreeOccluderWindings( shadowMidGlob.occluderCount, shadowMidGlob.occluders );
	}
	for ( int axis = 0; axis < 3; axis++ )
		shadowMidGlob.mins[axis] -= 1.0f;
	for ( int axis = 0; axis < 3; axis++ )
		shadowMidGlob.maxs[axis] += 1.0f;
}

bool ShadowFragmentsMergeable( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	const triSurfProps_t	*props0 = surf0->props;
	const triSurfProps_t	*props1 = surf1->props;
	if ( props0 == props1 )
		return true;
	if ( Vec3Dot( props0->plane, props1->plane ) < 0.9f )
		return false;
	const winding_t *w = surf1->verts.w;
	for ( int ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		float					dist = Vec3Dot( w->p[ptIndex], props1->plane ) - props1->plane[3];
		if ( dist * dist > 0.0001f )
			return false;
		dist = Vec3Dot( w->p[ptIndex], props0->plane ) - props0->plane[3];
		if ( dist * dist > 0.0001f )
			return false;
	}
	return true;
}

#line 811
void LerpShadowPoint( const void *from, const void *to, double lerp, void *result )
{
#line 817
	assert( from );
	assert( to );
	assert( result );
	const ShadowPoint	*pt0 = (const ShadowPoint *)from;
	const ShadowPoint	*pt1 = (const ShadowPoint *)to;
	ShadowPoint			*out = (ShadowPoint *)result;
	for ( int axis = 0; axis < 3; axis++ )
		out->xyz[axis] = (pt1->xyz[axis] - pt0->xyz[axis]) * lerp + pt0->xyz[axis];
	Vec3Lerp( pt0->projected, pt1->projected, lerp, out->projected );
	out->edgeFlags[0] = pt1->edgeFlags[1];
	out->edgeFlags[1] = pt0->edgeFlags[0];
}

static void GetShadowProjBounds( vec3_t mins, vec3_t maxs )
{
	Vec3Set( mins, shadowMidGlob.projMins[0], shadowMidGlob.projMins[1], 0.0f );
	Vec3Set( maxs, shadowMidGlob.projMaxs[0], shadowMidGlob.projMaxs[1], 0.0f );
}

bool ShadowFragmentsOverlap( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	return BoundsOverlap( surf0->mins, surf0->maxs, surf1->mins, surf1->maxs ) != 0;
}

static void BuildFlangePlane( const winding_t *w, vec4_t plane, const float *normal, int prevIndex, int ptIndex, byte outward )
{
	vec3_t	edge;

	Vec3Sub( w->p[ptIndex], w->p[prevIndex], edge );
	Vec3Cross( edge, normal, plane );
	Vec3Normalize( plane );
	plane[3] = Vec3Dot( w->p[prevIndex], plane );
	if ( outward )
		plane[3] -= SHADOW_FLANGE_DIST;
}

static bool IntersectFlangePlanes( const float *plane0, const float *plane1, const float *plane2, vec3_t xyz, const float *fallback )
{
	const float	*planes[3];
	vec3_t		dir;
	float		dist;

	planes[0] = plane0;
	planes[1] = plane1;
	planes[2] = plane2;
	if ( IntersectPlanes( planes, xyz ) )
		return true;
	if ( !fallback )
		return false;
	Vec3Add( plane0, plane1, dir );
	Vec3Normalize( dir );
	Vec3Mad( fallback, -SHADOW_FLANGE_DIST, dir, xyz );
	dist = -(Vec3Dot( plane2, xyz ) - plane2[3]);
	Vec3Mad( xyz, dist, plane2, xyz );
	return true;
}

#line 834
static void FlattenShadowFragment( triSurf_t *fragment )
{
	winding_t		*w;
	ShadowPoint		*pts;
	int				ptIndex;

	CheckWindingPlane( fragment->verts.w, fragment->props->plane, fragment->props->plane[3] );
	w = fragment->verts.w;
	assertWithInt( w->numpoints > 0, w->numpoints );
	pts = (ShadowPoint *)fragment->verts.auxData;
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		Vec3Set( w->p[ptIndex], pts[ptIndex].projected[0], pts[ptIndex].projected[1], 0.0f );
	}
	Vec4Copy( fragment->props->plane, fragment->props->texVecs[0] );
	Vec4Set( fragment->props->plane, 0.0f, 0.0f, 1.0f, 0.0f );
}

#line 852
static void UnflattenShadowFragment( triSurf_t *fragment )
{
	winding_t		*w;
	ShadowPoint		*pts;
	int				ptIndex;

	w = fragment->verts.w;
	pts = (ShadowPoint *)fragment->verts.auxData;
	assertWithInt( w->numpoints > 0, w->numpoints );
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
		Vec3Copy( pts[ptIndex].xyz, w->p[ptIndex] );
	Vec4Copy( fragment->props->texVecs[0], fragment->props->plane );
	Vec4Clear( fragment->props->texVecs[0] );
}

void FlattenShadowFragments( void )
{
	triSurf_t	*fragment;

	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		FlattenShadowFragment( fragment );
}

void UnflattenShadowFragments( void )
{
	triSurf_t	*fragment;

	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		UnflattenShadowFragment( fragment );
}

void MergeTriSurfListIntoConcave( triSurf_t **visGroupList, const vec3_t mins, const vec3_t maxs, tree_t *tree, int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) );

void MergeShadowFragmentsInBounds( const vec3_t mins, const vec3_t maxs, tree_t *tree, int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) )
{
	BeginConcaveMerge( 0x400000, ShadowFragmentsMergeable, 1 );
	MergeTriSurfListIntoConcave( &shadowMidGlob.fragments, mins, maxs, tree, mergeCallback );
	EndConcaveMerge();
}

bool SegmentsCross2D( const float *a0, const float *a1, const float *b0, const float *b1, int axisX, int axisY );

#line 960
winding_t *BuildShadowFlange( triSurf_t *fragment, winding_t *w, ShadowPoint *pts, int ptIndex0, int ptIndex1 )
{
	vec4_t			sidePlanes[3];
	winding_t		*flange;
	int				prevIndex, nextIndex;
	int				axisX;
	int				axisY;

	prevIndex = (w->numpoints + ptIndex0 - 1) % w->numpoints;
	nextIndex = (ptIndex1 + 1) % w->numpoints;
	BuildFlangePlane( w, sidePlanes[0], fragment->props->plane, prevIndex, ptIndex0, pts[ptIndex0].edgeFlags[1] );
	BuildFlangePlane( w, sidePlanes[1], fragment->props->plane, ptIndex0, ptIndex1, 1 );
	BuildFlangePlane( w, sidePlanes[2], fragment->props->plane, ptIndex1, nextIndex, pts[ptIndex1].edgeFlags[0] );

	flange = AllocWinding( 4 );
	flange->numpoints = 4;
	Vec3Copy( w->p[ptIndex1], flange->p[0] );
	Vec3Copy( w->p[ptIndex0], flange->p[1] );
	IntersectFlangePlanes( sidePlanes[0], sidePlanes[1], fragment->props->plane, flange->p[2], w->p[ptIndex0] );
	IntersectFlangePlanes( sidePlanes[1], sidePlanes[2], fragment->props->plane, flange->p[3], w->p[ptIndex1] );
	CheckWindingPlane( flange, fragment->props->plane, fragment->props->plane[3] );
	if ( Vec3CompareEpsilon( flange->p[2], flange->p[3] ) )
	{
		flange->numpoints = 3;
		return flange;
	}
	Vec3ProjectionCoords( fragment->props->plane, &axisX, &axisY );
	bool crosses = SegmentsCross2D( flange->p[1], flange->p[2], flange->p[3], flange->p[0], axisX, axisY );
	if ( !crosses )
		return flange;

	{
		bool intersects = IntersectFlangePlanes( sidePlanes[0], sidePlanes[2], fragment->props->plane, flange->p[2], NULL );
		if ( intersects )
		{
#line 1004
			assert( fabs( Vec3Dot( fragment->props->plane, flange->p[2] ) - fragment->props->plane[3] ) < EQUAL_EPSILON );
			assert( fabs( Vec3Dot( sidePlanes[1], flange->p[0] ) - sidePlanes[1][3] - SHADOW_FLANGE_DIST ) < EQUAL_EPSILON );
			assert( fabs( Vec3Dot( sidePlanes[1], flange->p[1] ) - sidePlanes[1][3] - SHADOW_FLANGE_DIST ) < EQUAL_EPSILON );
			float dist = Vec3Dot( sidePlanes[1], flange->p[2] ) - sidePlanes[1][3] - SHADOW_FLANGE_DIST;
			if ( dist < 0 )
			{
				flange->numpoints = 3;
				return flange;
			}
		}
	}
	FreeWinding( flange );
	return NULL;
}


static int MergeShadowFragmentRuns( int baseIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize );
static int MergeNotchFragmentRuns( int baseIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize );

int MergeShadowFragmentGroup( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown )
{
	int		prevCount;
	int		baseIndex;

	do
	{
		prevCount = surfCount;
		for ( baseIndex = 0; baseIndex < surfCount; baseIndex++ )
			surfCount = MergeShadowFragmentRuns( baseIndex, surfs, windings, surfCount, auxElemSize );
	} while ( prevCount != surfCount );
	return surfCount;
}

int PlugFragmentNotches( triSurf_t **surfs, intWinding_t **windings, int surfCount, triSurf_t *baseSurf, intWinding_t *baseWinding );

int MergeNotchFragmentGroup( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown )
{
	int		prevCount;
	int		baseIndex;

	do
	{
		prevCount = surfCount;
		for ( baseIndex = 0; baseIndex < surfCount; baseIndex++ )
			surfCount = MergeNotchFragmentRuns( baseIndex, surfs, windings, surfCount, auxElemSize );
	} while ( prevCount != surfCount );
	return PlugFragmentNotches( surfs, windings, surfCount, baseSurf, baseWinding );
}

#line 1368
void FixShadowTJunctions( void )
{
	vec3_t	size;
	int		stepCount[3];
	vec3_t	stepSize;
	int		axis;
	vec3_t	mins;
	vec3_t	maxs;
	int		step[3];

	printf( "fixing shadow t-junctions...\n" );
	BuildGridTree( shadowMidGlob.mins, shadowMidGlob.maxs );
	LinkDrawTriSurfListIntoGridTree( shadowMidGlob.fragments );
	Vec3Sub( shadowMidGlob.maxs, shadowMidGlob.mins, size );
	for ( axis = 0; axis < 3; axis++ )
	{
		stepCount[axis] = (int)ceil( size[axis] * (1.0f / 128) + 0.001f );
		sanityCheckWithInt( stepCount[axis] > 0, stepCount );
		stepSize[axis] = size[axis] / stepCount[axis] + 0.001f;
	}
	for ( step[2] = 0; step[2] < stepCount[2]; step[2]++ )
	{
		mins[2] = step[2] * stepSize[2] + shadowMidGlob.mins[2];
		maxs[2] = mins[2] + stepSize[2];
		for ( step[1] = 0; step[1] < stepCount[1]; step[1]++ )
		{
			mins[1] = step[1] * stepSize[1] + shadowMidGlob.mins[1];
			maxs[1] = mins[1] + stepSize[1];
			for ( step[0] = 0; step[0] < stepCount[0]; step[0]++ )
			{
				mins[0] = step[0] * stepSize[0] + shadowMidGlob.mins[0];
				maxs[0] = mins[0] + stepSize[0];
				ForEachTriSurfInBounds( mins, maxs, AddTriSurfTJuncEdges );
				ForEachTriSurfInBounds( mins, maxs, FixTriSurfTJunctions );
				ResetTJunc();
			}
		}
	}
}

void TetherShadowFragmentHoles( void )
{
	triSurf_t	*fragment;

	printf( "simplifying holes in concave shadow casters...\n" );
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		TetherTriSurfHoles( fragment, fragment == (const triSurf_t *)0x2a89e670 ); // selected fragment for diagnostics
}

bool EdgeCrossesWinding( const winding_t *w, const float *p0, const float *p1, int axisX, int axisY );

static byte NotchCornerOpen( const float *test, const float *prev, const float *next, const float *corner )
{
	vec4_t	planes[2];
	float	dist[2];
	int		needed;

	planes[0][0] = corner[1] - prev[1];
	planes[0][1] = prev[0] - corner[0];
	Vec2Normalize( planes[0] );
	planes[0][2] = Vec2Dot( planes[0], corner ) + 0.01f;
	planes[1][0] = next[1] - corner[1];
	planes[1][1] = corner[0] - next[0];
	Vec2Normalize( planes[1] );
	planes[1][2] = Vec2Dot( planes[1], corner ) + 0.01f;
	if ( Vec2Dot( planes[0], next ) - planes[0][2] > 0 )
		needed = 2;
	else
		needed = 1;
	dist[0] = Vec2Dot( planes[0], test ) - planes[0][2];
	dist[1] = Vec2Dot( planes[1], test ) - planes[1][2];
	return (dist[0] > 0) + (dist[1] > 0) >= needed;
}

static bool NotchIsPluggable( const winding_t *otherW, const winding_t *baseW, int baseStart, int otherStart, int count, float bestNotchArea, float *notchArea )
{
	const float		*corner;
	const float		*end;
	const float		*otherPrev;
	const float		*otherNext;
	int				k;
	vec2_t			toPrev;
	vec2_t			toNext;

	corner = baseW->p[baseStart];
	end = baseW->p[(baseStart + count - 1) % baseW->numpoints];
	otherPrev = otherW->p[(otherW->numpoints + otherStart - 1) % otherW->numpoints];
	otherNext = otherW->p[(otherStart + 1) % otherW->numpoints];
	if ( EdgeCrossesWinding( baseW, corner, end, 0, 1 ) )
		return false;
	if ( EdgeCrossesWinding( otherW, corner, end, 0, 1 ) )
		return false;
	if ( !NotchCornerOpen( end, otherPrev, otherNext, corner ) )
		return false;
	*notchArea = 0;
	for ( k = 2; k < count; k++ )
	{
		Vec2Sub( baseW->p[(baseStart + k - 1) % baseW->numpoints], corner, toPrev );
		Vec2Sub( baseW->p[(baseStart + k) % baseW->numpoints], corner, toNext );
		*notchArea += toPrev[0] * toNext[1] - toPrev[1] * toNext[0];
	}
	if ( bestNotchArea >= *notchArea )
		return false;
	return true;
#line 1468
}

#line 1493
static int FindBestNotch( int dupCount, const winding_t *baseW, const winding_t *otherW, int start0, int start1, int *bestStart )
{
	int		bestCount;
	float	bestNotchArea;
	float	notchArea;
	int		offset;
	int		baseStart;
	int		otherStart;
	int		count;

	bestNotchArea = 0;
	bestCount = 0;
	for ( offset = 0; offset <= dupCount - 3; offset++ )
	{
		baseStart = (offset + start0) % baseW->numpoints;
		otherStart = (start1 + otherW->numpoints - offset) % otherW->numpoints;
		for ( count = dupCount - offset; count >= 3; count-- )
		{
			if ( NotchIsPluggable( otherW, baseW, baseStart, otherStart, count, bestNotchArea, &notchArea ) )
			{
				assert( notchArea > bestNotchArea );
				bestNotchArea = notchArea;
				bestCount = count;
				*bestStart = baseStart;
			}
		}
	}
	return bestCount;
}

static winding_t *ProjectedWindingFromShadowPoints( int ptCount, const ShadowPoint *pts )
{
	winding_t	*w;
	int			ptIndex;

	w = AllocWinding( ptCount );
	w->numpoints = ptCount;
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
		Vec3Set( w->p[ptIndex], pts[ptIndex].projected[0], pts[ptIndex].projected[1], 0.0f );
	return w;
}

bool NotchFragmentsOverlap( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	return BoundsOverlap( surf0->mins, surf0->maxs, surf1->mins, surf1->maxs ) != 0;
}

#line 1548
int PlugFragmentNotches( triSurf_t **surfs, intWinding_t **windings, int surfCount, triSurf_t *baseSurf, intWinding_t *baseWinding )
{
	ShadowPoint		*ptsBase;
	winding_t		*baseW;
	winding_t		*otherW;
	int				surfIndex;
	int				dupCount;
	int				start0;
	int				start1;
	int				notchCount;
	int				notchStart;
	ShadowPoint		*ptsOther;

	ptsBase = (ShadowPoint *)baseWinding->auxData;
	baseW = ProjectedWindingFromShadowPoints( baseWinding->ptCount, ptsBase );
	for ( surfIndex = 0; surfIndex < surfCount; surfIndex++ )
	{
		for ( ;; )
		{
			dupCount = FindSharedIntWindingRun( baseWinding, windings[surfIndex], &start0, &start1 );
			sanityCheckMsg( dupCount <= baseWinding->ptCount, va( "%i > %i", dupCount, baseWinding->ptCount ) );

			if ( dupCount < 3 || dupCount == baseWinding->ptCount )
				break;

			ptsOther = (ShadowPoint *)windings[surfIndex]->auxData;
			otherW = ProjectedWindingFromShadowPoints( windings[surfIndex]->ptCount, ptsOther );
			notchCount = FindBestNotch( dupCount, baseW, otherW, start0, start1, &notchStart );
			if ( !notchCount )
			{
				FreeWinding( otherW );
				break;
			}

			FreeWinding( otherW );
			FreeWinding( baseW );
			RemoveIntWindingRun( baseWinding, baseSurf->auxElemSize, notchStart, notchCount );
#line 1591
			sanityCheck( ptsBase == baseWinding->auxData );
			baseW = ProjectedWindingFromShadowPoints( baseWinding->ptCount, ptsBase );
		}
	}
	FreeWinding( baseW );
	return surfCount;
}

#line 1609
bool NotchFragmentsGroupable( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	vec4_t				plane;
	const winding_t		*w;
	const ShadowPoint	*pts;
	int					ptIndex;

	if ( surf0 == surf1 )
		return false;
	Vec4Copy( surf0->props->texVecs[0], plane );
	w = surf1->verts.w;
	pts = (const ShadowPoint *)surf1->verts.auxData;
	assertWithInt( w->numpoints > 0, w->numpoints );
	for ( ptIndex = 0; ptIndex < w->numpoints; ptIndex++ )
	{
		if ( Vec3Dot( plane, pts[ptIndex].xyz ) - plane[3] > 0 )
			return false;
	}
	return true;
}

#line 1631
bool ShadowFragmentIsConvex( triSurf_t *surf )
{
	const winding_t	*w;
	int				prevIndex;
	int				ptIndex;
	int				nextIndex;
	vec2_t			toPrev;
	vec2_t			toNext;

	assert( surf );
	assert( surf->verts.w );
	assertWithInt( surf->verts.w->numpoints >= 3, surf->verts.w->numpoints );
	w = surf->verts.w;
	if ( w->numpoints == 3 )
		return true;
	prevIndex = w->numpoints - 2;
	ptIndex = w->numpoints - 1;
	for ( nextIndex = 0; nextIndex < w->numpoints; nextIndex++ )
	{
		sanityCheckWithFloat( w->p[ptIndex][2] == 0, w->p[ptIndex][2] );
		Vec2Sub( w->p[prevIndex], w->p[ptIndex], toPrev );
		Vec2Sub( w->p[nextIndex], w->p[ptIndex], toNext );
		if ( toPrev[0] * toNext[1] - toPrev[1] * toNext[0] < -0.001f )
			return false;
		prevIndex = ptIndex;
		ptIndex = nextIndex;
	}
	return true;
}

#line 1683
void EmitShadowFragmentTri( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex )
{
	vec3_t	xyz[3];
	vec4_t	plane;

	assert( surf );
	assert( surf->verts.w );
	assert( surf->verts.auxData );
	Vec3Copy( surf->verts.w->p[i0], xyz[0] );
	Vec3Copy( surf->verts.w->p[i1], xyz[1] );
	Vec3Copy( surf->verts.w->p[i2], xyz[2] );
	if ( PlaneFromPoints( plane, xyz[0], xyz[1], xyz[2] ) )
		AddShadowTri( xyz );
}

void TriangulateShadowFragments( void )
{
	triSurf_t	*fragment;
	triSurf_t	*next;

	printf( "triangulating concave shadow casters...\n" );
	SetTrisTransientMode( TRIS_TRANSIENT_WORIG, qtrue );
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = next )
	{
		next = fragment->visGroupNext;
		fragment->transient.wOrig = CopyWinding( fragment->verts.w );
		TesselateTriSurf( fragment, CELLNUM_UNKNOWN, 0, EmitShadowFragmentTri );
		FreeTriSurf( fragment );
	}
	shadowMidGlob.fragments = NULL;
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
}

void CalcShadowMidNodeBounds_r( ShadowMidNode *node )
{
	int		childIndex;
	int		triIndex;

	ClearBounds( node->mins, node->maxs );
	if ( !node->childCount )
	{
		for ( triIndex = 0; triIndex < node->triCount; triIndex++ )
			ExpandBounds( node->tris[triIndex].mins, node->tris[triIndex].maxs, node->mins, node->maxs );
	}
	else
	{
		for ( childIndex = 0; childIndex < node->childCount; childIndex++ )
		{
			CalcShadowMidNodeBounds_r( &node->children[childIndex] );
			ExpandBounds( node->children[childIndex].mins, node->children[childIndex].maxs, node->mins, node->maxs );
		}
	}
}

void SortShadowCasters( void )
{
	GenericAabbTreeOptions	options;
	int						triIndex;
	int						nodeCount;
	int						nodeIndex;

	printf( "sorting shadow tris...\n" );
	options.items = shadowMidGlob.tris;
	options.itemCount = shadowMidGlob.triCount;
	options.itemSize = sizeof( ShadowMidTri );
	options.reorderBounds = 0;
	options.mins = new vec3_t[shadowMidGlob.triCount];
	options.maxs = new vec3_t[shadowMidGlob.triCount];
	if ( !options.mins || !options.maxs )
		Error( "Out of memory in SortShadowCasters getting mins/maxs\n" );
	for ( triIndex = 0; triIndex < shadowMidGlob.triCount; triIndex++ )
	{
		Vec3Copy( shadowMidGlob.tris[triIndex].mins, options.mins[triIndex] );
		Vec3Copy( shadowMidGlob.tris[triIndex].maxs, options.maxs[triIndex] );
	}
	options.maxNodes = 2 * I_max( 1, shadowMidGlob.triCount / 8 ) - 1;
	options.nodes = new GenericAabbTree[options.maxNodes];
	options.minItemsPerLeaf = 8;
	options.maxLeafItems = 32;
	nodeCount = BuildAabbTree( &options );
	delete[] options.mins;
	delete[] options.maxs;
	shadowMidGlob.nodes = new ShadowMidNode[nodeCount];
	if ( !shadowMidGlob.nodes )
		Error( "Out of memory in SortShadowCasters getting aabb nodes\n" );
	for ( nodeIndex = 0; nodeIndex < nodeCount; nodeIndex++ )
	{
		shadowMidGlob.nodes[nodeIndex].triCount = options.nodes[nodeIndex].itemCount;
		shadowMidGlob.nodes[nodeIndex].tris = &shadowMidGlob.tris[options.nodes[nodeIndex].firstItem];
		shadowMidGlob.nodes[nodeIndex].childCount = options.nodes[nodeIndex].childCount;
		shadowMidGlob.nodes[nodeIndex].children = &shadowMidGlob.nodes[options.nodes[nodeIndex].firstChild];
	}
	CalcShadowMidNodeBounds_r( shadowMidGlob.nodes );
	delete[] options.nodes;
}

void SnapShadowCasterVerts( void )
{
	triSurf_t	*fragment;
	triSurf_t	*next;
	vec3_t		*verts;
	int			vertCount;
	int			firstVert;
	int			*vertRemap;
	int			snapped[MAX_POINTS_ON_CONCAVE_WINDING];
	int			pointCount;
	int			ptIndex;

	printf( "snapping and merging shadow caster vertices...\n" );
	vertCount = 0;
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		vertCount += fragment->verts.w->numpoints;
	verts = new vec3_t[vertCount];
	if ( !verts )
		Error( "Out of memory snapping %i shadow verts\n", vertCount );
	firstVert = 0;
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
	{
		memcpy( verts[firstVert], fragment->verts.w->p, fragment->verts.w->numpoints * sizeof( vec3_t ) );
		firstVert += fragment->verts.w->numpoints;
	}
	vertRemap = MergeCloseVerts( verts[0], 3, sizeof( vec3_t ), vertCount, 0.1f );
	SnapMergedVerts( verts[0], sizeof( vec3_t ), vertCount, 0, vertRemap );
	firstVert = 0;
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = next )
	{
		next = fragment->visGroupNext;
		pointCount = SnapWindingToMergedVerts( firstVert, fragment->verts.w->numpoints, vertRemap, snapped, fragment->verts.auxData, sizeof( ShadowPoint ) );
		firstVert += fragment->verts.w->numpoints;
		if ( pointCount >= 3 )
		{
			for ( ptIndex = 0; ptIndex < pointCount; ptIndex++ )
				Vec3Copy( verts[snapped[ptIndex]], fragment->verts.w->p[ptIndex] );
			fragment->verts.w->numpoints = pointCount;
		}
		else
		{
			UnlinkTriSurf( fragment, &shadowMidGlob.fragments );
			FreeTriSurf( fragment );
		}
	}
	FreeMergedVerts( vertRemap );
	delete[] verts;
}

// Dead-code reconstruction (not original source). This returns true; no surviving caller or published merge-policy declaration identifies it.
bool ShadowFragmentsAlwaysMergeable( void )
{
	return true;
}

// Dead-code reconstruction (not original source). This returns its third argument; no surviving caller identifies the arguments or merge policy.
int ShadowFragmentMergeResult( int baseIndex, int otherIndex, int mergedIndex )
{
	return mergedIndex;
}

// Dead-code reconstruction (not original source). This is an empty routine; no surviving caller or callback declaration identifies it.
void ShadowFragmentMergeDone( void )
{
}

static int MergeShadowFragmentRuns( int baseIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize )
{
	intWinding_t	*w0;
	intWinding_t	*w1;
	intWinding_t	*merged;
	triSurf_t		*surf;
	int				otherIndex;
	int				dupCount;
	int				start0;
	int				start1;
	int				newStart1;

	w0 = windings[baseIndex];
	for ( otherIndex = baseIndex + 1; otherIndex < surfCount; otherIndex++ )
	{
		w1 = windings[otherIndex];
		if ( !BoundsOverlap( surfs[baseIndex]->mins, surfs[baseIndex]->maxs, surfs[otherIndex]->mins, surfs[otherIndex]->maxs ) )
			continue;
		dupCount = FindSharedIntWindingRun( w0, w1, &start0, &start1 );
		if ( !dupCount )
			continue;
		if ( dupCount == w0->ptCount )
		{
			surf = surfs[baseIndex];
			surfs[baseIndex] = surfs[otherIndex];
			surfs[otherIndex] = surf;
			windings[baseIndex] = w1;
			windings[otherIndex] = w0;
			w0 = windings[baseIndex];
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
			merged = MergeIntWindings( w0, w1, auxElemSize, baseIndex, otherIndex, start0, start1, dupCount );
			ExpandBounds( surfs[otherIndex]->mins, surfs[otherIndex]->maxs, surfs[baseIndex]->mins, surfs[baseIndex]->maxs );
			FreeTriSurf( surfs[otherIndex] );
			memmove( &surfs[otherIndex], &surfs[otherIndex + 1], (surfCount - otherIndex - 1) * sizeof( surfs[0] ) );
			FreeIntWinding( w0 );
			FreeIntWinding( w1 );
			surfCount--;
			w0 = merged;
			windings[baseIndex] = w0;
			memmove( &windings[otherIndex], &windings[otherIndex + 1], (surfCount - otherIndex) * sizeof( windings[0] ) );
			windings[surfCount] = NULL;
		}
		otherIndex = baseIndex;
	}
	return surfCount;
}

static int MergeNotchFragmentRuns( int baseIndex, triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize )
{
	intWinding_t	*w0;
	intWinding_t	*w1;
	intWinding_t	*merged;
	triSurf_t		*surf;
	int				otherIndex;
	int				dupCount;
	int				start0;
	int				start1;
	int				newStart1;

	w0 = windings[baseIndex];
	for ( otherIndex = baseIndex + 1; otherIndex < surfCount; otherIndex++ )
	{
		w1 = windings[otherIndex];
		if ( !BoundsOverlap( surfs[baseIndex]->mins, surfs[baseIndex]->maxs, surfs[otherIndex]->mins, surfs[otherIndex]->maxs ) )
			continue;
		dupCount = FindSharedIntWindingRun( w0, w1, &start0, &start1 );
		if ( !dupCount )
			continue;
		if ( dupCount == w0->ptCount )
		{
			surf = surfs[baseIndex];
			surfs[baseIndex] = surfs[otherIndex];
			surfs[otherIndex] = surf;
			windings[baseIndex] = w1;
			windings[otherIndex] = w0;
			w0 = windings[baseIndex];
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
			merged = MergeIntWindings( w0, w1, auxElemSize, baseIndex, otherIndex, start0, start1, dupCount );
			ExpandBounds( surfs[otherIndex]->mins, surfs[otherIndex]->maxs, surfs[baseIndex]->mins, surfs[baseIndex]->maxs );
			FreeTriSurf( surfs[otherIndex] );
			memmove( &surfs[otherIndex], &surfs[otherIndex + 1], (surfCount - otherIndex - 1) * sizeof( surfs[0] ) );
			FreeIntWinding( w0 );
			FreeIntWinding( w1 );
			surfCount--;
			w0 = merged;
			windings[baseIndex] = w0;
			memmove( &windings[otherIndex], &windings[otherIndex + 1], (surfCount - otherIndex) * sizeof( windings[0] ) );
			windings[surfCount] = NULL;
		}
		otherIndex = baseIndex;
	}
	return surfCount;
}

void MergeShadowFragments( tree_t *tree )
{
	printf( "merging into concave shadow casters...\n" );
	SetTrisTransientMode( TRIS_TRANSIENT_MERGE_CHECK_COUNT, qfalse );
	BeginConcaveMerge( 0x400000, ShadowFragmentsMergeable, 1 );
	MergeTriSurfListIntoConcave( &shadowMidGlob.fragments, shadowMidGlob.mins, shadowMidGlob.maxs, tree, MergeShadowFragmentGroup );
	EndConcaveMerge();
	SnapShadowFragmentsToPlanes();
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
}

void MergeCopiesIntoTriSurfList( triSurf_t **listHead, const vec3_t mins, const vec3_t maxs, bool (*SkipCallback)( triSurf_t *surf ), int (*mergeCallback)( triSurf_t **surfs, intWinding_t **windings, int surfCount, int auxElemSize, triSurf_t *baseSurf, intWinding_t *baseWinding, int unknown ) );

void PlugShadowNotches( void )
{
	triSurf_t	*fragment;
	vec3_t		mins;
	vec3_t		maxs;

	printf( "plugging notches in shadow casting geometry...\n" );
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		FlattenShadowFragment( fragment );
	BeginConcaveMerge( 0x400000, NotchFragmentsGroupable, 0 );
	SetTrisTransientMode( TRIS_TRANSIENT_MERGE_CHECK_COUNT, qfalse );
	GetShadowProjBounds( mins, maxs );
	MergeCopiesIntoTriSurfList( &shadowMidGlob.fragments, mins, maxs, ShadowFragmentIsConvex, MergeNotchFragmentGroup );
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
	EndConcaveMerge();
	for ( fragment = shadowMidGlob.fragments; fragment; fragment = fragment->visGroupNext )
		UnflattenShadowFragment( fragment );
}

void BuildShadowMidpoint( tree_t *tree )
{
	if ( shadowMidGlob.triCount )
	{
		AllocGridTree();
		SetTJuncAuxElemSize( sizeof( ShadowPoint ) );
		lerpAuxDataCallback = LerpShadowPoint;
		SortShadowCasters();
		FindMinimalShadowCasters();
		MergeShadowFragments( tree );
		TetherShadowFragmentHoles();
		PlugShadowNotches();
		FixShadowTJunctions();
		SnapShadowCasterVerts();
		TriangulateShadowFragments();
		FreeTriSurfProps();
		lerpAuxDataCallback = NULL;
		SetTJuncAuxElemSize( 0 );
		FreeGridTree();
	}
	EndShadowMidpoint();
}
