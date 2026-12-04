#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "../common/q_round.h"

// Remove triangle-surface t-junctions by collecting points on edge lines
// in distance order and inserting points that lie strictly inside each edge.
// Lines are indexed by direction or by a per-axis grid for axial edges.

#line 16
#define	MAX_TJUNC_POINTS				0x40000
#define	MAX_EDGE_LINES					0x10000
#define	TJUNC_GRID_SIZE					128
#define	TJUNC_DIR_SIZE					8

enum
{
	TJUNC_POINT_FORWARD		= 1,
	TJUNC_POINT_BACKWARD	= 2,
	TJUNC_POINT_DEGENERATE	= 4
};

struct TJuncPoint
{
	float				dist;
	vec3_t				xyz;
	void				*auxData;
	int					flags;
	TJuncPoint			*prev;
	TJuncPoint			*next;
};

struct TJuncLine
{
	vec4_t				planes[2];
	vec3_t				dir;
	vec3_t				origin;
	float				epsilonSq;
	TJuncLine			*gridNext;
	TJuncLine			*dirNext;
	TJuncPoint			points;
};

struct TJuncGlobals
{
	TJuncLine			lines[MAX_EDGE_LINES];
	TJuncLine			*grid[3][TJUNC_GRID_SIZE][TJUNC_GRID_SIZE];
	TJuncPoint			points[MAX_TJUNC_POINTS];
	int					auxElemSize;
	byte				*auxData;
	TJuncLine			*dirLines[3][TJUNC_DIR_SIZE][TJUNC_DIR_SIZE];
	bool				useGrid;
	int					lineCount;
	int					pointCount;
	vec3_t				mins;
	vec3_t				maxs;
	float				epsilonSq;
	float				dirSearchLengthSq;
};

static TJuncGlobals tjuncGlob;

static void ClearTJuncHash( void )
{
	if ( tjuncGlob.useGrid )
		memset( tjuncGlob.grid, 0, sizeof( tjuncGlob.grid ) );
	memset( tjuncGlob.dirLines, 0, sizeof( tjuncGlob.dirLines ) );
}

void ResetTJunc( void )
{
	tjuncGlob.lineCount = 0;
	tjuncGlob.pointCount = 0;
	ClearTJuncHash();
}

static void ClearTJuncPoints( void )
{
	int			lineIndex;
	TJuncLine	*line;

	for ( lineIndex = 0; lineIndex < tjuncGlob.lineCount; lineIndex++ )
	{
		line = &tjuncGlob.lines[lineIndex];
		line->points.next = &line->points;
		line->points.prev = &line->points;
	}
	tjuncGlob.pointCount = 0;
}

static void MergeTJuncPoint( const vec3_t xyz, int flags, const TJuncLine *line, TJuncPoint *point )
{
	float	oldDist0;
	float	oldDist1;
	float	newDist0;
	float	newDist1;

	point->flags |= flags;
	oldDist0 = Vec3Dot( point->xyz, line->planes[0] ) - line->planes[0][3];
	oldDist1 = Vec3Dot( point->xyz, line->planes[1] ) - line->planes[1][3];
	newDist0 = Vec3Dot( xyz, line->planes[0] ) - line->planes[0][3];
	newDist1 = Vec3Dot( xyz, line->planes[1] ) - line->planes[1][3];
	if ( oldDist0 * oldDist0 + oldDist1 * oldDist1 > newDist0 * newDist0 + newDist1 * newDist1 )
		Vec3Copy( xyz, point->xyz );
}

static void AddTJuncPoint( const vec3_t xyz, const void *auxData, float dist, int flags, TJuncLine *line )
{
	TJuncPoint	*point;
	TJuncPoint	*insert;
	float		delta;

	if ( tjuncGlob.pointCount == MAX_TJUNC_POINTS )
		Error( "MAX_TJUNC_POINTS" );
	point = &tjuncGlob.points[tjuncGlob.pointCount];
	point->dist = dist;
	Vec3Copy( xyz, point->xyz );
	point->auxData = NULL;
	point->flags = flags;
	for ( insert = line->points.next; insert != &line->points; insert = insert->next )
	{
		delta = insert->dist - point->dist;
		if ( delta * delta < line->epsilonSq )
		{
			if ( !tjuncGlob.auxElemSize || !memcmp( auxData, insert->auxData, tjuncGlob.auxElemSize ) )
			{
				MergeTJuncPoint( xyz, flags, line, insert );
				return;
			}
		}
		if ( point->dist < insert->dist )
			break;
	}
	if ( tjuncGlob.auxElemSize )
	{
		point->auxData = tjuncGlob.auxData + tjuncGlob.pointCount * tjuncGlob.auxElemSize;
		memcpy( point->auxData, auxData, tjuncGlob.auxElemSize );
	}
	tjuncGlob.pointCount++;
	point->prev = insert->prev;
	point->next = insert;
	insert->prev->next = point;
	insert->prev = point;
}

static void AddTJuncLinePoints( const vec3_t start, const vec3_t end, TJuncLine *line, const void *startAuxData, const void *endAuxData, float epsilonSq )
{
	float	dist[2];
	float	delta;
	int		flags;

	dist[0] = Vec3Dot( start, line->dir );
	dist[1] = Vec3Dot( line->dir, end );
	delta = dist[1] - dist[0];
	if ( delta * delta < epsilonSq )
		flags = TJUNC_POINT_DEGENERATE;
	else if ( delta < 0 )
		flags = TJUNC_POINT_BACKWARD;
	else
		flags = TJUNC_POINT_FORWARD;
	if ( line->epsilonSq > epsilonSq )
		line->epsilonSq = epsilonSq;
	AddTJuncPoint( start, startAuxData, dist[0], flags, line );
	AddTJuncPoint( end, endAuxData, dist[1], flags, line );
}

static TJuncLine **TJuncGridCell( int axis, const vec3_t xyz )
{
	int		axis0;
	int		axis1;
	int		s;
	int		t;

	axis0 = ~axis & 1;
	axis1 = ~axis & 2;
	s = FastFloor( ( xyz[axis0] - tjuncGlob.mins[axis0] ) / ( tjuncGlob.maxs[axis0] - tjuncGlob.mins[axis0] + 1.0f ) * TJUNC_GRID_SIZE );
	if ( s < 0 )
		s = 0;
	else if ( s > TJUNC_GRID_SIZE - 1 )
		s = TJUNC_GRID_SIZE - 1;
	t = FastFloor( ( xyz[axis1] - tjuncGlob.mins[axis1] ) / ( tjuncGlob.maxs[axis1] - tjuncGlob.mins[axis1] + 1.0f ) * TJUNC_GRID_SIZE );
	if ( t < 0 )
		t = 0;
	else if ( t > TJUNC_GRID_SIZE - 1 )
		t = TJUNC_GRID_SIZE - 1;
	return &tjuncGlob.grid[axis][t][s];
}

static void TJuncDirCoords( const vec3_t dir, int *face, int *s, int *t )
{
	int		axis;

	axis = Vec3MajorAxis( dir );
	*s = FastFloor( ( dir[~axis & 1] / dir[axis] + 1.0f ) * 7.99999f );
	*t = FastFloor( ( dir[~axis & 2] / dir[axis] + 1.0f ) * 7.99999f );
	*face = axis;
}

void AddTJuncLine( const vec3_t start, const vec3_t end, const void *startAuxData, const void *endAuxData, int gridAxis, float epsilonSq )
{
	TJuncLine	*line;
	vec3_t		delta;
	int			face;
	int			s;
	int			t;
	TJuncLine	**cell;

	if ( tjuncGlob.lineCount == MAX_EDGE_LINES )
		Error( "MAX_EDGE_LINES" );
	line = &tjuncGlob.lines[tjuncGlob.lineCount];
	Vec3Sub( end, start, delta );
	if ( Vec3NormalizeTo( delta, line->dir ) == 0 )
		return;
	Vec3Copy( start, line->origin );
	MakeNormalVectors( line->dir, line->planes[0], line->planes[1] );
	line->planes[0][3] = Vec3Dot( line->planes[0], start );
	line->planes[1][3] = Vec3Dot( start, line->planes[1] );
	line->points.prev = &line->points;
	line->points.next = &line->points;
	line->epsilonSq = epsilonSq;
	TJuncDirCoords( delta, &face, &s, &t );
	s >>= 1;
	t >>= 1;
	line->dirNext = tjuncGlob.dirLines[face][t][s];
	tjuncGlob.dirLines[face][t][s] = line;
	AddTJuncLinePoints( start, end, line, startAuxData, endAuxData, epsilonSq );
	tjuncGlob.lineCount++;
	if ( gridAxis >= 0 )
	{
		cell = TJuncGridCell( gridAxis, start );
		line->gridNext = *cell;
		*cell = line;
	}
}

static float TJuncLineDistSq( const TJuncLine *line, const vec3_t start, const vec3_t end, float maxDistSq )
{
	float	distSq[4];
	float	dist;
	float	best;

	dist = Vec3Dot( start, line->planes[0] ) - line->planes[0][3];
	distSq[0] = dist * dist;
	if ( distSq[0] > maxDistSq )
		return distSq[0];
	dist = Vec3Dot( start, line->planes[1] ) - line->planes[1][3];
	distSq[1] = dist * dist;
	if ( distSq[1] > maxDistSq )
		return distSq[1];
	dist = Vec3Dot( end, line->planes[0] ) - line->planes[0][3];
	distSq[2] = dist * dist;
	if ( distSq[2] > maxDistSq )
		return distSq[2];
	dist = Vec3Dot( end, line->planes[1] ) - line->planes[1][3];
	distSq[3] = dist * dist;
	if ( distSq[3] > maxDistSq )
		return distSq[3];
	best = distSq[0];
	if ( best < distSq[1] )
		best = distSq[1];
	if ( best < distSq[2] )
		best = distSq[2];
	if ( best < distSq[3] )
		best = distSq[3];
	return best;
}

#line 283
static TJuncLine *TJuncDirCellLines( int face, int s, int t )
{
	for ( ;; )
	{
		if ( s == -1 )
		{
			if ( face == 0 )
			{
				t = 7 - t;
				s = 0;
				face = 1;
			}
			else if ( face == 1 )
			{
				s = 0;
				t = 7 - t;
				face = 0;
			}
			else
			{
				s = 7 - t;
				face = 1;
				t = 0;
			}
			continue;
		}
		if ( s == TJUNC_DIR_SIZE )
		{
			if ( face == 0 )
			{
				s = 7;
				face = 1;
			}
			else if ( face == 1 )
			{
				s = 7;
				face = 0;
			}
			else
			{
				s = t;
				face = 1;
				t = 7;
			}
			continue;
		}
		if ( t == -1 )
		{
			if ( face == 0 )
			{
				t = 0;
				s = 7 - s;
				face = 2;
			}
			else if ( face == 1 )
			{
				t = 7 - s;
				s = 0;
				face = 2;
			}
			else
			{
				t = 0;
				s = 7 - s;
				face = 0;
			}
			continue;
		}
		if ( t == TJUNC_DIR_SIZE )
		{
			if ( face == 0 )
			{
				t = 7;
				face = 2;
			}
			else if ( face == 1 )
			{
				t = s;
				s = 7;
				face = 2;
			}
			else
			{
				t = 7;
				face = 0;
			}
			continue;
		}
		break;
	}
	assertWithInt( face >= 0 && face < 3, face );
	assertWithInt( s >= 0 && s < TJUNC_DIR_SIZE, s );
	assertWithInt( t >= 0 && t < TJUNC_DIR_SIZE, t );
	return tjuncGlob.dirLines[face][t][s];
}

static float FindTJuncLineInDirCell( int t, int s, TJuncLine **bestLine, const vec3_t start, const vec3_t end, int face, float bestDistSq )
{
	TJuncLine	*line;
	float		distSq;

	for ( line = TJuncDirCellLines( face, s, t ); line; line = line->dirNext )
	{
		distSq = TJuncLineDistSq( line, start, end, bestDistSq );
		if ( bestDistSq > distSq )
		{
			bestDistSq = distSq;
			*bestLine = line;
		}
	}
	return bestDistSq;
}

static TJuncLine *FindTJuncLineByDir( const vec3_t dir, const vec3_t start, const vec3_t end, float bestDistSq )
{
	int			face;
	int			s;
	int			t;
	int			ds;
	int			dt;
	TJuncLine	*bestLine;

	TJuncDirCoords( dir, &face, &s, &t );
	s = ( s + 1 ) >> 1;
	t = ( t + 1 ) >> 1;
	bestLine = NULL;
	for ( dt = -1; dt != 1; dt++ )
	{
		for ( ds = -1; ds != 1; ds++ )
			bestDistSq = FindTJuncLineInDirCell( t + dt, s + ds, &bestLine, start, end, face, bestDistSq );
	}
	return bestLine;
}

static TJuncLine *FindTJuncLineBruteForce( const vec3_t start, const vec3_t end, float bestDistSq )
{
	TJuncLine	*bestLine;
	int			lineIndex;
	TJuncLine	*line;
	float		distSq;

	bestLine = NULL;
	for ( lineIndex = 0; lineIndex < tjuncGlob.lineCount; lineIndex++ )
	{
		line = &tjuncGlob.lines[lineIndex];
		distSq = TJuncLineDistSq( line, start, end, bestDistSq );
		if ( bestDistSq > distSq )
		{
			bestDistSq = distSq;
			bestLine = line;
		}
	}
	return bestLine;
}

static TJuncLine *FindTJuncLineNoGrid( const vec3_t start, const vec3_t end, const vec3_t dir, float bestDistSq )
{
	if ( Vec3LengthSq( dir ) > tjuncGlob.dirSearchLengthSq )
		return FindTJuncLineByDir( dir, start, end, bestDistSq );
	return FindTJuncLineBruteForce( start, end, bestDistSq );
}

static TJuncLine *FindTJuncLineInGrid( int gridAxis, const vec3_t start, const vec3_t end, float bestDistSq )
{
	TJuncLine	*bestLine;
	TJuncLine	*line;
	float		distSq;

	bestLine = NULL;
	for ( line = *TJuncGridCell( gridAxis, start ); line; line = line->gridNext )
	{
		distSq = TJuncLineDistSq( line, start, end, bestDistSq );
		if ( bestDistSq > distSq )
		{
			bestDistSq = distSq;
			bestLine = line;
		}
	}
	return bestLine;
}

#line 484
static TJuncLine *FindTJuncLine( const vec3_t start, const vec3_t end, int gridAxis, float *epsilonSq )
{
	vec3_t	delta;
	float	maxEpsilonSq;
	float	halfLengthSq;

	maxEpsilonSq = tjuncGlob.epsilonSq;
	Vec3Sub( start, end, delta );
	halfLengthSq = Vec3LengthSq( delta ) * 0.25f;
	if ( tjuncGlob.epsilonSq > halfLengthSq )
		maxEpsilonSq = halfLengthSq;
	assert( epsilonSq );
	*epsilonSq = maxEpsilonSq;
	if ( gridAxis < 0 )
		return FindTJuncLineNoGrid( start, end, delta, maxEpsilonSq );
	return FindTJuncLineInGrid( gridAxis, start, end, maxEpsilonSq );
}

static int TJuncEdgeGridAxis( const vec3_t start, const vec3_t end )
{
	vec3_t	delta;
	float	epsilonSq;
	int		axisBits;

	if ( !tjuncGlob.useGrid )
		return -1;
	Vec3Sub( start, end, delta );
	epsilonSq = tjuncGlob.epsilonSq * 0.25f;
	axisBits = delta[0] * delta[0] > epsilonSq ? 1 : 0;
	axisBits |= delta[1] * delta[1] > epsilonSq ? 2 : 0;
	axisBits |= delta[2] * delta[2] > epsilonSq ? 4 : 0;
	switch ( axisBits )
	{
	case 1:
		return 0;
	case 2:
		return 1;
	case 4:
		return 2;
	default:
		return -1;
	}
}

static void AddTJuncEdge( const vec3_t start, const vec3_t end, const void *startAuxData, const void *endAuxData )
{
	int			gridAxis;
	TJuncLine	*line;
	float		epsilonSq;

	gridAxis = TJuncEdgeGridAxis( start, end );
	line = FindTJuncLine( start, end, gridAxis, &epsilonSq );
	if ( !line )
		AddTJuncLine( start, end, startAuxData, endAuxData, gridAxis, epsilonSq );
	else
		AddTJuncLinePoints( start, end, line, startAuxData, endAuxData, epsilonSq );
}

#include "tris.h"
#include "tris_auxdata.h"
#line 543
#line 548
static void AddTriVertsTJuncEdges( const triVerts_t *verts )
{
	const winding_t	*w;
	int				i;
	int				j;
	const byte		*auxData;
	const byte		*prevAuxData;

	assert( verts );
	assert( verts->w );
	assert( verts->auxData || tjuncGlob.auxElemSize == 0 );
	w = verts->w;
	auxData = (const byte *)verts->auxData;
	prevAuxData = auxData + ( w->numpoints - 1 ) * tjuncGlob.auxElemSize;
	for ( i = 0, j = w->numpoints - 1; i < w->numpoints; j = i, i++ )
	{
		AddTJuncEdge( w->p[j], w->p[i], prevAuxData, auxData );
		prevAuxData = auxData;
		auxData += tjuncGlob.auxElemSize;
	}
}

#line 572
void AddTriSurfTJuncEdges( triSurf_t *surf )
{
	int		holeIndex;

	assertMsg( surf->auxElemSize == tjuncGlob.auxElemSize || tjuncGlob.auxElemSize == 0, va( "%i %i", surf->auxElemSize, tjuncGlob.auxElemSize ) );
	AddTriVertsTJuncEdges( &surf->verts );
	for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		AddTriVertsTJuncEdges( &surf->holes[holeIndex] );
}

static void AddTriSurfsTJuncEdges( triSurf_t **surfs, int surfCount )
{
	int		surfIndex;

	for ( surfIndex = 0; surfIndex < surfCount; surfIndex++ )
		AddTriSurfTJuncEdges( surfs[surfIndex] );
}

#line 619
void FixTriVertsTJunctions( triVerts_t *verts, int auxElemSize, const vec4_t plane )
{
	vec3_t			points[MAX_POINTS_ON_CONCAVE_WINDING];
	byte			*auxData;
	winding_t		*w;
	int				i;
	int				next;
	int				j;
	TJuncLine		*line;
	float			epsilonSq;
	float			epsilon;
	float			dist;
	float			nextDist;
	TJuncPoint		*point;
	float			planeDist;
	const float		*start;
	const float		*end;

	if ( auxElemSize )
		auxData = new byte[auxElemSize * MAX_POINTS_ON_CONCAVE_WINDING];
	else
		auxData = NULL;
	w = verts->w;
	j = 0;
	for ( i = 0; i < w->numpoints; i++ )
	{
		if ( j == MAX_POINTS_ON_CONCAVE_WINDING )
			Error( "MAX_POINTS_ON_CONCAVE_WINDING" );
		Vec3Copy( w->p[i], points[j] );
		if ( auxElemSize )
			CopyAuxData( auxElemSize, verts->auxData, i, 1, auxData, j );
		j++;
		next = ( i + 1 ) % w->numpoints;
		start = w->p[i];
		end = w->p[next];
		line = FindTJuncLine( start, end, TJuncEdgeGridAxis( start, end ), &epsilonSq );
		if ( !line )
			continue;
		if ( line->epsilonSq > epsilonSq )
			line->epsilonSq = epsilonSq;
		epsilon = sqrt( line->epsilonSq );
		dist = Vec3Dot( line->dir, start );
		nextDist = Vec3Dot( line->dir, end );
		for ( point = dist < nextDist ? line->points.next : line->points.prev; point != &line->points; point = dist < nextDist ? point->next : point->prev )
		{
			if ( dist < nextDist )
			{
				if ( point->dist > nextDist - epsilon )
					break;
			}
			else
			{
				if ( point->dist < nextDist + epsilon )
					break;
			}
			if ( ( dist < nextDist && point->dist > dist + epsilon ) || ( dist > nextDist && point->dist < dist - epsilon ) )
			{
				planeDist = DotProduct( plane, point->xyz ) - plane[3];
				if ( planeDist > -epsilon && planeDist < epsilon )
				{
					if ( j == MAX_POINTS_ON_CONCAVE_WINDING )
						Error( "MAX_POINTS_ON_CONCAVE_WINDING" );
					Vec3Copy( point->xyz, points[j] );
					if ( auxElemSize )
						lerpAuxDataCallback( (byte *)verts->auxData + i * auxElemSize, (byte *)verts->auxData + ( i + 1 ) % w->numpoints * auxElemSize, ( point->dist - dist ) / ( nextDist - dist ), auxData + j * auxElemSize );
					j++;
				}
			}
		}
	}
	assert( j >= verts->w->numpoints );
	if ( j > verts->w->numpoints )
	{
		FreeWinding( verts->w );
		verts->w = AllocWinding( j );
		verts->w->numpoints = j;
		memcpy( verts->w->p, points, verts->w->numpoints * sizeof( vec3_t ) );
		if ( auxElemSize )
		{
			delete[] verts->auxData;
			verts->auxData = new byte[j * auxElemSize];
			memcpy( verts->auxData, auxData, j * auxElemSize );
		}
	}
	delete[] auxData;
}

void ForEachTJuncPointOnEdge( const vec3_t start, const vec3_t end, void (*callback)( const vec3_t xyz, const void *auxData, int flags, int direction ) )
{
	TJuncLine	*line;
	float		epsilonSq;
	float		epsilon;
	float		startDist;
	float		endDist;
	TJuncPoint	*point;

	line = FindTJuncLine( start, end, TJuncEdgeGridAxis( start, end ), &epsilonSq );
	if ( !line )
		return;
	if ( line->epsilonSq > epsilonSq )
		line->epsilonSq = epsilonSq;
	epsilon = sqrt( line->epsilonSq );
	startDist = Vec3Dot( line->dir, start );
	endDist = Vec3Dot( end, line->dir );
	if ( startDist < endDist )
	{
		for ( point = line->points.next; point != &line->points && point->dist <= endDist + epsilon; point = point->next )
		{
			if ( point->dist > startDist - epsilon )
				callback( point->xyz, point->auxData, point->flags, TJUNC_POINT_FORWARD );
		}
	}
	else
	{
		for ( point = line->points.prev; point != &line->points && point->dist >= endDist - epsilon; point = point->prev )
		{
			if ( point->dist < startDist + epsilon )
				callback( point->xyz, point->auxData, point->flags, TJUNC_POINT_BACKWARD );
		}
	}
}

void FixTriSurfTJunctions( triSurf_t *surf )
{
	int		holeIndex;

	FixTriVertsTJunctions( &surf->verts, surf->auxElemSize, surf->props->plane );
	for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		FixTriVertsTJunctions( &surf->holes[holeIndex], surf->auxElemSize, surf->props->plane );
}

#line 763
void FixTJunctions( triSurf_t **surfs, int surfCount, triSurf_t *extraSurf )
{
	int		surfIndex;

	assert( tjuncGlob.lineCount == 0 );
	assert( tjuncGlob.pointCount == 0 );
	if ( extraSurf )
		AddTriSurfTJuncEdges( extraSurf );
	AddTriSurfsTJuncEdges( surfs, surfCount );
	ClearTJuncPoints();
	if ( extraSurf )
		AddTriSurfTJuncEdges( extraSurf );
	AddTriSurfsTJuncEdges( surfs, surfCount );
	for ( surfIndex = 0; surfIndex < surfCount; surfIndex++ )
		FixTriSurfTJunctions( surfs[surfIndex] );
	ResetTJunc();
}

#line 793
static void RemoveTriVertsDuplicatePoints( triVerts_t *verts, int auxElemSize )
{
	winding_t	*w;
	byte		*auxData;
	int			i;
	int			next;

	assert( verts );
	assert( verts->w );
	assert( verts->auxData || auxElemSize == 0 );

	w = verts->w;
	auxData = (byte *)verts->auxData;

	assertWithInt( w->numpoints > 0 && w->numpoints < MAX_POINTS_ON_CONCAVE_WINDING, w->numpoints );
	for ( i = 0; i < w->numpoints; )
	{
		next = ( i + 1 ) % w->numpoints;
		if ( Vec3CompareEpsilon( w->p[i], w->p[next] ) )
		{
			if ( !next )
			{
				i--;
			}
			else
			{
				memmove( w->p[i], w->p[next], ( w->numpoints - next ) * sizeof( vec3_t ) );
				if ( auxElemSize )
					memmove( auxData + i * auxElemSize, auxData + next * auxElemSize, ( w->numpoints - next ) * auxElemSize );
			}
			w->numpoints--;
		}
		else
		{
			i++;
		}
	}
}

void RemoveTriSurfDuplicatePoints( triSurf_t *surf )
{
	int		holeIndex;

	RemoveTriVertsDuplicatePoints( &surf->verts, surf->auxElemSize );
	for ( holeIndex = 0; holeIndex < surf->holeCount; holeIndex++ )
		RemoveTriVertsDuplicatePoints( &surf->holes[holeIndex], surf->auxElemSize );
}

static void FixTriSurf( triSurf_t *surf )
{
	FixTriSurfTJunctions( surf );
	RemoveTriSurfDuplicatePoints( surf );
}

static void FixTJunctionsInBounds_r( const vec3_t mins, const vec3_t maxs, void (*callback)( triSurf_t *surf ) )
{
	int		maxCount;
	int		count;
	vec3_t	v;		// the bounds size, then the split point
	int		octant;
	vec3_t	childMins;
	vec3_t	childMaxs;

	Vec3Sub( maxs, mins, v );
	if ( v[0] >= 8 || v[1] >= 8 || v[2] >= 8 )
		maxCount = 256;
	else
		maxCount = 0x7FFFFFFF;
	count = CountTriSurfsInBounds( mins, maxs, maxCount );
	if ( count <= 1 )
		return;
	if ( count > maxCount )
	{
	Vec3Add( mins, maxs, v );
	Vec3Scale( v, 0.5f, v );
	for ( octant = 0; octant < 8; octant++ )
	{
		if ( octant & 1 )
		{
			childMins[0] = mins[0];
			childMaxs[0] = v[0];
		}
		else
		{
			childMins[0] = v[0];
			childMaxs[0] = maxs[0];
		}
		if ( octant & 2 )
		{
			childMins[1] = mins[1];
			childMaxs[1] = v[1];
		}
		else
		{
			childMins[1] = v[1];
			childMaxs[1] = maxs[1];
		}
		if ( octant & 4 )
		{
			childMins[2] = mins[2];
			childMaxs[2] = v[2];
		}
		else
		{
			childMins[2] = v[2];
			childMaxs[2] = maxs[2];
		}
		FixTJunctionsInBounds_r( childMins, childMaxs, callback );
	}
	return;
	}
	ForEachTriSurfInBounds( mins, maxs, AddTriSurfTJuncEdges );
	ForEachTriSurfInBounds( mins, maxs, callback );
	ResetTJunc();
}

void FixTJunctionsInBounds( const vec3_t mins, const vec3_t maxs )
{
	FixTJunctionsInBounds_r( mins, maxs, FixTriSurf );
}

void LinkTriSurfListIntoGridTree( triSurf_t *list )
{
	triSurf_t	*surf;

	for ( surf = list; surf; surf = surf->visGroupNext )
		LinkTriSurfIntoGridTree( surf );
}

void LinkDrawTriSurfListIntoGridTree( triSurf_t *list )
{
	triSurf_t	*surf;

	for ( surf = list; surf; surf = surf->visGroupNext )
	{
		if ( !surf->props->noDraw )
			LinkTriSurfIntoGridTree( surf );
	}
}

void SetTJuncBounds( const vec3_t mins, const vec3_t maxs )
{
	VectorCopy( mins, tjuncGlob.mins );
	VectorCopy( maxs, tjuncGlob.maxs );
}

void SetTJuncEpsilon( float epsilon )
{
	float	dirSearchLength;

	tjuncGlob.epsilonSq = epsilon * epsilon;
	dirSearchLength = epsilon * 23.0f;
	tjuncGlob.dirSearchLengthSq = dirSearchLength * dirSearchLength;
}

void SetTJuncUseGrid( bool useGrid )
{
	tjuncGlob.useGrid = useGrid;
}

#line 970
void SetTJuncAuxElemSize( int auxElemSize )
{
	assert( tjuncGlob.pointCount == 0 );
	if ( auxElemSize == tjuncGlob.auxElemSize )
		return;
	tjuncGlob.auxElemSize = auxElemSize;
	delete[] tjuncGlob.auxData;
	if ( tjuncGlob.auxElemSize )
		tjuncGlob.auxData = new byte[tjuncGlob.auxElemSize << 16];
	else
		tjuncGlob.auxData = NULL;
}
