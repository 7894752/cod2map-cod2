#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_vector.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../src/universal/assertive.h"
#include <float.h>

// Triangulate concave triangle-surface windings by ear clipping.
// Insert self t-junctions and remove degenerate spikes before clipping;
// untangle crossing edges if no ear can be clipped.

#line 16
#define SELF_TJUNC_EPSILON	0.1225f
#define MAX_SELF_TJUNCS		16384

struct selfTJunc_t
{
	int			edgeIndex;		// the vertex that starts the split edge
	float		dist;			// distance along the edge
	int			vertIndex;		// the vertex inserted into the edge
	void		*auxData;
};

// a 2D edge line of an ear triangle
struct triSide_t
{
	double		normal[2];
	double		dist;
	double		alongDist;
	double		length;
	double		height;			// distance of the opposite vertex
};

enum
{
	TRI_CLIP_EAR_FORBIDDING_COINCIDENT,
	TRI_CLIP_EAR_ALLOWING_COINCIDENT
};

struct triCtrl_t
{
	int			command;
	float		epsilon;
};

// ear clipping passes, tried in order until one finds an ear
static const triCtrl_t triCtrl[] =
{
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 2.0f },
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 0.5f },
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 0.125f },
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 0.01f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 2.0f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 0.5f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 0.125f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 0.01f },
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 0.0005f },
	{ TRI_CLIP_EAR_FORBIDDING_COINCIDENT, 0.0f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 0.0005f },
	{ TRI_CLIP_EAR_ALLOWING_COINCIDENT, 0.0f }
};

static int selfTJuncCount;
static int degenerateCount;

int GetTrisTransientMode( void );
void SetTrisTransientMode( int mode, qboolean keepTransients );

#include "../common/q_shared.h"
#include "tris_auxdata.h"
#include "tris.h"
static void FindSelfTJuncs( winding_t **w, winding_t **wOrig, void **auxData, int auxElemSize, const float *normal );
static int SegmentsIntersect2D( const float *b0, const float *a0, const float *a1, int axisX, const float *b1, int axisY, vec3_t mid, float *fracA, float *fracB );
static void RemoveDegenerateTris( winding_t *w, winding_t *wOrig, byte *auxData, int auxElemSize );
bool UntangleTriSurf( triSurf_t *surf, int axisX, int axisY, float epsilon );

static int CompareSelfTJuncs( const void *a, const void *b )
{
	const selfTJunc_t	*tjunc0;
	const selfTJunc_t	*tjunc1;

	tjunc0 = (const selfTJunc_t *)a;
	tjunc1 = (const selfTJunc_t *)b;
	if ( tjunc0->edgeIndex != tjunc1->edgeIndex )
		return tjunc0->edgeIndex - tjunc1->edgeIndex;
	return tjunc0->dist < tjunc1->dist ? -1 : 1;
}

inline double SignedDistanceAlongSide( const triSide_t *side, const float *v, int x, int y )
{
	return v[x] * side->normal[1] - v[y] * side->normal[0] - side->alongDist;
}

inline double SignedDistanceFromSide( const triSide_t *side, const float *v, int x, int y )
{
	return v[y] * side->normal[1] + v[x] * side->normal[0] - side->dist;
}

static byte PointOutsideSide( const float *v, int x, const triSide_t *side, int y )
{
	double	dist;

	dist = SignedDistanceFromSide( side, v, x, y );
	if ( dist < 0 )
		return true;
	return dist > side->height;
}

static byte PointBehindSide( const triSide_t *side, int x, const float *v, int y )
{
	return SignedDistanceFromSide( side, v, x, y ) < 0;
}

#line 433
void SetupSide( const float *v0, const float *v1, int x, int y, triSide_t *side )
{
	double	scale;

	side->normal[0] = v0[y] - v1[y];
	side->normal[1] = v1[x] - v0[x];
	side->length = sqrt( side->normal[0] * side->normal[0] + side->normal[1] * side->normal[1] );
	assert( side->length > 0 );
	scale = 1.0 / side->length;
	side->normal[0] *= scale;
	side->normal[1] *= scale;

	side->dist = v0[y] * side->normal[1] + v0[x] * side->normal[0];
	side->alongDist = v0[x] * side->normal[1] - v0[y] * side->normal[0];
	assert( fabs( SignedDistanceAlongSide( side, v1, x, y ) - side->length ) < EQUAL_EPSILON );
}

static byte PointOutsideTriSides( const float *v, int x, const triSide_t *side0, const triSide_t *side2, const triSide_t *side1, int y )
{
	return PointBehindSide( side0, x, v, y ) || PointBehindSide( side1, x, v, y ) || !PointBehindSide( side2, x, v, y );
}

static bool PointsOutsideTriSides( const float *v0, const float *v1, int x, int y, const triSide_t *side0, const triSide_t *side1, const triSide_t *side2 )
{
	if ( !PointOutsideTriSides( v0, x, side0, side2, side1, y ) )
		return false;
	return PointOutsideTriSides( v1, x, side0, side2, side1, y );
}

static byte PointPairsCoincident2D( const winding_t *w, int x, int y, int i0, int j0, int i1, int j1 )
{
	return w->p[i0][x] == w->p[j0][x] && w->p[i0][y] == w->p[j0][y] && w->p[i1][x] == w->p[j1][x] && w->p[i1][y] == w->p[j1][y];
}

static double TriangleMinAngleCosine( double length0, double length1, double length2 )
{
	if ( length0 < length1 )
	{
		if ( length0 < length2 )
			return (length1 * length1 + length2 * length2 - length0 * length0) * 0.5 / (length1 * length2);
	}
	else if ( length1 < length2 )
	{
		return (length0 * length0 + length2 * length2 - length1 * length1) * 0.5 / (length0 * length2);
	}
	return (length0 * length0 + length1 * length1 - length2 * length2) * 0.5 / (length0 * length1);
}

static bool SetupEarSides( const winding_t *w, int prev, int ear, float epsilon, triSide_t *side1, triSide_t *side2, int next, int x, int y, triSide_t *side0 )
{
	SetupSide( w->p[prev], w->p[next], x, y, side0 );
	side0->height = SignedDistanceFromSide( side0, w->p[ear], x, y );
	if ( side0->height < epsilon )
		return false;
	SetupSide( w->p[next], w->p[ear], x, y, side1 );
	side1->height = SignedDistanceFromSide( side1, w->p[prev], x, y );
	if ( side1->height < epsilon )
		return false;
	SetupSide( w->p[ear], w->p[prev], x, y, side2 );
	side2->height = SignedDistanceFromSide( side2, w->p[next], x, y );
	if ( side2->height < epsilon )
		return false;
	side0->dist -= epsilon;
	side1->dist -= epsilon;
	side2->dist -= epsilon;
	side0->height += epsilon + epsilon;
	side1->height += epsilon + epsilon;
	side2->height += epsilon + epsilon;
	return true;
}

static bool EarIsValid( int prev, int ear, int next, int y, bool allowCoincident, const triSide_t *side0, const triSide_t *side1, const triSide_t *side2, const winding_t *w, int x )
{
	int		scanPrev;
	int		scan;
	int		scanNext;

	scanPrev = next;
	scan = (next + 1) % w->numpoints;
	scanNext = (next + 2) % w->numpoints;
	for ( ; scan != prev; scanPrev = scan, scan = scanNext, scanNext = (scanNext + 1) % w->numpoints )
	{
		if ( PointOutsideSide( w->p[scan], x, side0, y ) || PointOutsideSide( w->p[scan], x, side1, y ) || PointOutsideSide( w->p[scan], x, side2, y ) )
		continue;
		if ( w->p[scan][x] == w->p[prev][x] && w->p[scan][y] == w->p[prev][y] )
		{
			if ( !PointsOutsideTriSides( w->p[scanPrev], w->p[scanNext], x, y, side0, side2, side1 ) )
				return false;
			if ( !allowCoincident && PointPairsCoincident2D( w, x, y, scanPrev, ear, scanNext, (w->numpoints + prev - 1) % w->numpoints ) )
				return false;
		}
		else if ( w->p[scan][x] == w->p[ear][x] && w->p[scan][y] == w->p[ear][y] )
		{
			if ( !PointsOutsideTriSides( w->p[scanPrev], w->p[scanNext], x, y, side2, side1, side0 ) )
				return false;
			if ( !allowCoincident && PointPairsCoincident2D( w, x, y, scanPrev, next, scanNext, prev ) )
				return false;
		}
		else if ( w->p[scan][x] == w->p[next][x] && w->p[scan][y] == w->p[next][y] )
		{
			if ( !PointsOutsideTriSides( w->p[scanPrev], w->p[scanNext], x, y, side1, side0, side2 ) )
				return false;
			if ( !allowCoincident && PointPairsCoincident2D( w, x, y, scanPrev, (next + 1) % w->numpoints, scanNext, ear ) )
				return false;
		}
		else
		{
			return false;
		}
	}
	return true;
#line 546
}

static triSurf_t *LoadTestTriSurf( void )
{
	FILE			*f;
	triSurfProps_t	*props;
	int				numpoints;
	winding_t		*w;
	winding_t		*wOrig;
	triSurf_t		*surf;

	f = fopen( "winding.bin", "rb" );
	if ( !f )
		return NULL;
	props = new triSurfProps_t;
	fread( props, sizeof( *props ), 1, f );
	fread( &numpoints, sizeof( numpoints ), 1, f );
	w = AllocWinding( numpoints );
	w->numpoints = numpoints;
	wOrig = AllocWinding( numpoints );
	wOrig->numpoints = numpoints;
	fread( w->p, sizeof( vec3_t ), numpoints, f );
	fread( wOrig->p, sizeof( vec3_t ), numpoints, f );
	fclose( f );
	surf = new triSurf_t;
	memset( surf, 0, sizeof( *surf ) );
	surf->verts.w = w;
	surf->props = props;
	surf->transient.wOrig = wOrig;
	return surf;
}

static void EmitTestTri( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex )
{
}

static void RemoveTriSurfVert( int vertIndex, triSurf_t *surf );

#line 590
void ClipTriSurfEar( triSurf_t *surf, int cellIndex, int cullGroupIndex, int axisX, int axisY, void (*emitTri)( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex ) )
{
	winding_t	*w;
	winding_t	*wOrig;
	triSide_t		side0;
	triSide_t		side1;
	triSide_t		side2;
	int			ctrlIndex;
	int			prev;
	int			ear;
	int			next;
	int			bestEar;
	int			beforePrev;
	int			afterNext;
	float		epsilon;
	bool		allowCoincident;
	double		cosine;
	double		bestCosine;

	for ( ;; )
	{
#line 609
		assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );
		w = surf->verts.w;
		bestCosine = FLT_MAX;
		wOrig = surf->transient.wOrig;
		bestEar = -1;

		for ( ctrlIndex = 0; bestEar == -1; ctrlIndex++ )
		{
			if ( ctrlIndex >= sizeof( triCtrl ) / sizeof( triCtrl[0] ) )
				break;

#line 620
			sanityCheck( triCtrl[ctrlIndex].command == TRI_CLIP_EAR_FORBIDDING_COINCIDENT || triCtrl[ctrlIndex].command == TRI_CLIP_EAR_ALLOWING_COINCIDENT );
			allowCoincident = triCtrl[ctrlIndex].command == TRI_CLIP_EAR_ALLOWING_COINCIDENT;
			epsilon = triCtrl[ctrlIndex].epsilon;
			prev = w->numpoints - 2;
			ear = prev + 1;
			for ( next = 0; next < w->numpoints; prev = ear, ear = next, next++ )
			{
				if ( !SetupEarSides( w, prev, ear, epsilon, &side1, &side2, next, axisX, axisY, &side0 ) )
					continue;
				cosine = TriangleMinAngleCosine( side0.length, side1.length, side2.length );
				if ( cosine >= bestCosine )
					continue;
				if ( !EarIsValid( prev, ear, next, axisY, allowCoincident, &side0, &side1, &side2, w, axisX ) )
					continue;
				bestCosine = cosine;
				bestEar = ear;
			}
		}
		if ( bestEar >= 0 )
			break;
		if ( !UntangleTriSurf( surf, axisX, axisY, 0.1f ) && !UntangleTriSurf( surf, axisX, axisY, 0.01f ) && !UntangleTriSurf( surf, axisX, axisY, 0.001f ) )
		{
			Error( "code bug: triangulation failed! %08x\n", surf );
			break;
		}
	}
	next = (bestEar + 1) % w->numpoints;
	prev = (w->numpoints + bestEar - 1) % w->numpoints;
	emitTri( surf, prev, bestEar, next, cellIndex, cullGroupIndex );
	RemoveTriSurfVert( bestEar, surf );
	if ( bestEar != w->numpoints )
	{
		next--;
		if ( !bestEar )
			prev--;
	}
	beforePrev = (w->numpoints + prev - 1) % w->numpoints;
	afterNext = (next + 1) % w->numpoints;
	if ( Vec3Compare( w->p[prev], w->p[afterNext] ) || Vec3Compare( w->p[beforePrev], w->p[next] ) )
		RemoveDegenerateTris( w, wOrig, (byte *)surf->verts.auxData, surf->auxElemSize );
}

#line 753
void TesselateTriSurf( triSurf_t *surf, int cellIndex, int cullGroupIndex, void (*emitTri)( const triSurf_t *surf, int i0, int i1, int i2, int cellIndex, int cullGroupIndex ) )
{
	vec3_t	normal;
	vec_t	dist;
	int		axisX;
	int		axisY;

	assert( (cellIndex == CELLNUM_UNKNOWN && cullGroupIndex >= 0) || (cellIndex >= 0 && cullGroupIndex == -1) );
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );
	if ( surf->verts.w->numpoints == 3 )
	{
		emitTri( surf, 0, 1, 2, cellIndex, cullGroupIndex );
		return;
	}
	FindSelfTJuncs( &surf->verts.w, &surf->transient.wOrig, &surf->verts.auxData, surf->auxElemSize, surf->props->plane );
	RemoveDegenerateTris( surf->verts.w, surf->transient.wOrig, (byte *)surf->verts.auxData, surf->auxElemSize );
	if ( surf->verts.w->numpoints < 3 )
		return;
	if ( !PlaneFromPointList( surf->verts.w->numpoints, surf->verts.w->p, normal, &dist ) )
		return;
	Vec3ProjectionCoords( normal, &axisX, &axisY );
	while ( surf->verts.w->numpoints > 3 )
		ClipTriSurfEar( surf, cellIndex, cullGroupIndex, axisX, axisY, emitTri );
	if ( surf->verts.w->numpoints == 3 )
		emitTri( surf, 0, 1, 2, cellIndex, cullGroupIndex );
}

extern "C" void TestTesselation( void )
{
	triSurf_t	*surf;

	surf = LoadTestTriSurf();
	if ( !surf )
		return;
	SetTrisTransientMode( TRIS_TRANSIENT_WORIG, qtrue );
	TesselateTriSurf( surf, CELLNUM_UNKNOWN, 0, EmitTestTri );
	SetTrisTransientMode( TRIS_TRANSIENT_NONE, qtrue );
}

#line 72
static void InsertSelfTJuncs( selfTJunc_t *tjuncs, int tjuncCount, winding_t **w, winding_t **wOrig, void **auxData, int auxElemSize )
{
	winding_t	*newW;
	winding_t	*newWOrig;
	void		*newAuxData;
	int			newCount;
	int			tjuncIndex;
	int			i;
	int			vertIndex;

	assert( w );
	assert( wOrig );
	assert( auxData );
	assert( *w );
	assert( *wOrig );
	assertWithInt( auxElemSize ? *auxData != 0 : *auxData == 0, auxElemSize );

	selfTJuncCount += tjuncCount;
	if ( tjuncCount > 1 )
		qsort( tjuncs, tjuncCount, sizeof( *tjuncs ), CompareSelfTJuncs );

	newW = AllocWinding( (*w)->numpoints + tjuncCount );
	newWOrig = AllocWinding( (*wOrig)->numpoints + tjuncCount );
	if ( auxElemSize )
		newAuxData = new byte[((*w)->numpoints + tjuncCount) * auxElemSize];
	else
		newAuxData = NULL;

	newCount = 0;
	tjuncIndex = 0;
	for ( i = 0; i < (*w)->numpoints; i++ )
	{
		Vec3Copy( (*w)->p[i], newW->p[newCount] );
		Vec3Copy( (*wOrig)->p[i], newWOrig->p[newCount] );
		if ( auxElemSize )
			CopyAuxData( auxElemSize, *auxData, i, 1, newAuxData, newCount );
		newCount++;
		for ( ; tjuncIndex < tjuncCount; tjuncIndex++ )
		{
			if ( tjuncs[tjuncIndex].edgeIndex != i )
				break;
			if ( !tjuncIndex || tjuncs[tjuncIndex - 1].edgeIndex != i || tjuncs[tjuncIndex].dist - tjuncs[tjuncIndex - 1].dist > EQUAL_EPSILON )
			{
				vertIndex = tjuncs[tjuncIndex].vertIndex;
				Vec3Copy( (*w)->p[vertIndex], newW->p[newCount] );
				Vec3Copy( (*wOrig)->p[vertIndex], newWOrig->p[newCount] );
				if ( auxElemSize )
					CopyAuxData( auxElemSize, tjuncs[tjuncIndex].auxData, 0, 1, newAuxData, newCount );
				newCount++;
			}
			if ( auxElemSize )
				delete[] (byte *)tjuncs[tjuncIndex].auxData;
		}
	}
	newW->numpoints = newCount;
	newWOrig->numpoints = newCount;

	FreeWinding( *w );
	FreeWinding( *wOrig );
	delete[] (byte *)*auxData;

	*w = newW;
	*wOrig = newWOrig;
	*auxData = newAuxData;
}

#line 74
static void FindSelfTJuncs( winding_t **w, winding_t **wOrig, void **auxData, int auxElemSize, const float *normal )
{
	selfTJunc_t	tjuncs[MAX_SELF_TJUNCS];
	int			tjuncCount;
	int			axisX;
	int			axisY;
	int			prev;
	int			i;
	int			offset;
	int			j;
	vec2_t		dir;
	float		length;
	float		startAlong;
	float		startPerp;
	float		perp;
	float		along;

	Vec3ProjectionCoords( normal, &axisX, &axisY );
	tjuncCount = 0;
	prev = (*w)->numpoints - 1;
	for ( i = 0; i < (*w)->numpoints; i++ )
	{
		dir[0] = (*w)->p[i][axisX] - (*w)->p[prev][axisX];
		dir[1] = (*w)->p[i][axisY] - (*w)->p[prev][axisY];
		length = Vec2Normalize( dir );
		startAlong = dir[0] * (*w)->p[prev][axisX] + dir[1] * (*w)->p[prev][axisY];
		startPerp = dir[1] * (*w)->p[prev][axisX] - dir[0] * (*w)->p[prev][axisY];
		for ( offset = 1; offset < (*w)->numpoints - 1; offset++ )
		{
			j = (i + offset) % (*w)->numpoints;
			perp = dir[1] * (*w)->p[j][axisX] - dir[0] * (*w)->p[j][axisY] - startPerp;
			if ( perp * perp >= SELF_TJUNC_EPSILON * SELF_TJUNC_EPSILON )
				continue;
			along = dir[0] * (*w)->p[j][axisX] + dir[1] * (*w)->p[j][axisY] - startAlong;
			if ( along <= SELF_TJUNC_EPSILON * 0.5f || length - SELF_TJUNC_EPSILON * 0.5f <= along )
				continue;
			tjuncs[tjuncCount].edgeIndex = prev;
			tjuncs[tjuncCount].dist = along;
			tjuncs[tjuncCount].vertIndex = j;
			if ( auxElemSize )
			{
				tjuncs[tjuncCount].auxData = new byte[auxElemSize];
				lerpAuxDataCallback( (byte *)*auxData + prev * auxElemSize, (byte *)*auxData + i * auxElemSize, along / length, tjuncs[tjuncCount].auxData );
			}
			else
			{
				tjuncs[tjuncCount].auxData = NULL;
			}
			tjuncCount++;
		}
		prev = i;
	}
	if ( tjuncCount )
		InsertSelfTJuncs( tjuncs, tjuncCount, w, wOrig, auxData, auxElemSize );
}

#line 220
static void RemoveDegenerateTris( winding_t *w, winding_t *wOrig, byte *auxData, int auxElemSize )
{
	int		i;
	int		im1;
	int		im2;

	im2 = w->numpoints - 2;
	im1 = w->numpoints - 1;
	for ( i = 0; i < w->numpoints; i++ )
	{
		if ( Vec3Compare( w->p[im2], w->p[i] ) )
		{
			w->numpoints -= 2;
			wOrig->numpoints -= 2;
			degenerateCount++;
			if ( w->numpoints < 3 )
			{
				degenerateCount++;
				return;
			}
			if ( im1 != w->numpoints && im2 != w->numpoints )
			{
				if ( !im1 )
				{
					memmove( w->p[0], w->p[2], w->numpoints * sizeof( vec3_t ) );
					memmove( wOrig->p[0], wOrig->p[2], wOrig->numpoints * sizeof( vec3_t ) );
					memmove( auxData, auxData + 2 * auxElemSize, w->numpoints * auxElemSize );
				}
				else
				{
					assert( w->numpoints + 2 - i > 0 );
					assert( im2 < i );
					memmove( w->p[im2], w->p[i], (w->numpoints - im2) * sizeof( vec3_t ) );
					memmove( wOrig->p[im2], wOrig->p[i], (wOrig->numpoints - im2) * sizeof( vec3_t ) );
					memmove( auxData + im2 * auxElemSize, auxData + (im2 + 2) * auxElemSize, (w->numpoints - im2) * auxElemSize );
				}
			}
			RemoveDegenerateTris( w, wOrig, auxData, auxElemSize );
			return;
		}
		im2 = im1;
		im1 = i;
	}
}

#line 265
static int SegmentsIntersect2D( const float *b0, const float *a0, const float *a1, int axisX, const float *b1, int axisY, vec3_t mid, float *fracA, float *fracB )
{
	vec3_t	dir;
	vec3_t	pointA;
	vec3_t	pointB;
	float	sideB0;
	float	sideB1;
	float	sideA0;
	float	sideA1;

	Vec3Sub( a1, a0, dir );
	sideB0 = (b0[axisX] - a0[axisX]) * dir[axisY] - (b0[axisY] - a0[axisY]) * dir[axisX];
	sideB1 = (b1[axisX] - a0[axisX]) * dir[axisY] - (b1[axisY] - a0[axisY]) * dir[axisX];
	if ( sideB0 <= -0.001f && sideB1 <= -0.001f )
		return 0;
	if ( sideB0 >= 0.001f && sideB1 >= 0.001f )
		return 0;
	Vec3Sub( b1, b0, dir );
	sideA0 = (a0[axisX] - b0[axisX]) * dir[axisY] - (a0[axisY] - b0[axisY]) * dir[axisX];
	sideA1 = (a1[axisX] - b0[axisX]) * dir[axisY] - (a1[axisY] - b0[axisY]) * dir[axisX];
	if ( sideA0 <= -0.001f && sideA1 <= -0.001f )
		return 0;
	if ( sideA0 >= 0.001f && sideA1 >= 0.001f )
		return 0;
	if ( sideB0 * sideB0 < 1.0f / 256 && sideB1 * sideB1 < 1.0f / 256 && sideA0 * sideA0 < 1.0f / 256 && sideA1 * sideA1 < 1.0f / 256 )
		return 2;
	*fracA = sideA0 / (sideA0 - sideA1);
	*fracB = sideB0 / (sideB0 - sideB1);
	Vec3Lerp( a0, a1, *fracA, pointA );
	Vec3Lerp( b0, b1, *fracB, pointB );
	Vec3Avg( pointB, pointA, mid );
	return 1;
}

#line 314
bool UntangleTriSurf( triSurf_t *surf, int axisX, int axisY, float epsilon )
{
	winding_t	*w;
	int			prevIndex[2];
	int			nextIndex[2];
	int			offset;
	int			endIndex[2];
	vec3_t		mid;
	float		fracA;
	float		fracB;
	float		epsilonSq;
	float		distSq[2];
	bool		moved;

#line 331
	assert( surf );
	assert( surf->verts.w );
	assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );

	w = surf->verts.w;
	epsilonSq = epsilon * epsilon;
	moved = false;
	prevIndex[0] = w->numpoints - 1;
	for ( nextIndex[0] = 0; nextIndex[0] < w->numpoints; nextIndex[0]++ )
	{
		for ( offset = 2; offset < w->numpoints - 2; offset++ )
		{
			prevIndex[1] = (prevIndex[0] + offset) % w->numpoints;
			nextIndex[1] = (prevIndex[1] + 1) % w->numpoints;
			if ( SegmentsIntersect2D( w->p[prevIndex[1]], w->p[prevIndex[0]], w->p[nextIndex[0]], axisX, w->p[nextIndex[1]], axisY, mid, &fracA, &fracB ) != 1 )
				continue;
			endIndex[0] = fracA < 0.5f ? prevIndex[0] : nextIndex[0];
			distSq[0] = Vec3DistanceSq( w->p[endIndex[0]], mid );
			if ( distSq[0] < epsilonSq )
				continue;
			endIndex[1] = fracB < 0.5f ? prevIndex[1] : nextIndex[1];
			distSq[1] = Vec3DistanceSq( w->p[endIndex[1]], mid );
			if ( distSq[1] < epsilonSq )
				continue;
			moved = true;
			Vec3Copy( mid, w->p[endIndex[distSq[1] < distSq[0]]] );
		}
		prevIndex[0] = nextIndex[0];
	}
	if ( !moved )
		return false;
	FindSelfTJuncs( &surf->verts.w, &surf->transient.wOrig, &surf->verts.auxData, surf->auxElemSize, surf->props->plane );
	return true;
}

#line 372
static void RemoveTriSurfVert( int vertIndex, triSurf_t *surf )
{
	winding_t	*w;
	winding_t	*wOrig;

	assert( GetTrisTransientMode() == TRIS_TRANSIENT_WORIG );
	w = surf->verts.w;
	w->numpoints--;
	wOrig = surf->transient.wOrig;
	wOrig->numpoints--;
	if ( vertIndex == w->numpoints )
		return;
	memmove( w->p[vertIndex], w->p[vertIndex + 1], (w->numpoints - vertIndex) * sizeof( vec3_t ) );
	memmove( wOrig->p[vertIndex], wOrig->p[vertIndex + 1], (wOrig->numpoints - vertIndex) * sizeof( vec3_t ) );
	if ( surf->auxElemSize )
		memmove( (byte *)surf->verts.auxData + vertIndex * surf->auxElemSize, (byte *)surf->verts.auxData + (vertIndex + 1) * surf->auxElemSize, (w->numpoints - vertIndex) * surf->auxElemSize );
}
