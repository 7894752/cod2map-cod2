#include "qbsp.h"
#include <float.h>
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"

extern int	brushMethod;

vec_t	WindingLargestTriangle( winding_t *w, const vec3_t normal, int *index0, int *index1, int *index2 );
void	CheckWindingPlane( winding_t *w, vec3_t normal, vec_t dist );


int		c_active_brushes;

int		c_nodes;

int		c_brushSidesRemoved;	// Counts removed brush sides.

// if a brush just barely pokes onto the other side,
// let it slide by without chopping
#define	PLANESIDE_EPSILON	0.001
#define	EDGE_LENGTH	0.2
//0.1

#define	MAX_BRUSH_POINTS		0x10000
#define	MAX_COLLISION_SIDES		256
#define	FIRST_NON_BBOX_SIDE		6

typedef struct
{
	vec3_t	xyz;
	int		planenums[3];
} brushPoint_t;

typedef struct
{
	vec3_t			xyz;
	unsigned int	frontCount;
	unsigned int	frontBits[MAX_COLLISION_SIDES / 32];
	unsigned int	backBits[MAX_COLLISION_SIDES / 32];
} capsulePoint_t;

typedef int (*brushPointCallback_t)( bspbrush_t *brush, float capsuleRadius, float capsuleOffsetZ, const int *planenums, const vec3_t xyz, int pointCount );

static union
{
	brushPoint_t	brush[MAX_BRUSH_POINTS];
	capsulePoint_t	capsule[MAX_BRUSH_POINTS];
} brushPoints;


/*
================
CountBrushList
================
*/
int	CountBrushList (bspbrush_t *brushes)
{
	int	c;

	c = 0;
	for ( ; brushes ; brushes = brushes->next)
		c++;
	return c;
}


/*
================
AllocBrush
================
*/
bspbrush_t *AllocBrush (int numsides)
{
	bspbrush_t	*bb;
	int			c;

	c = (int)&(((bspbrush_t *)0)->sides[numsides]);
	bb = malloc(c);
	memset (bb, 0, c);
	bb->cullgroup = -1;
	if (numthreads == 1)
		c_active_brushes++;
	return bb;
}

/*
================
FreeBrush
================
*/
void FreeBrush (bspbrush_t *brushes)
{
	int			i;

	for (i=0 ; i<brushes->sideCount ; i++)
		if (brushes->sides[i].winding)
			FreeWinding(brushes->sides[i].winding);
	if ( brushes->collisionSides != brushes->sides )
		free( brushes->collisionSides );
	free (brushes);
	if (numthreads == 1)
		c_active_brushes--;
}


/*
================
FreeBrushList
================
*/
void FreeBrushList (bspbrush_t *brushes)
{
	bspbrush_t	*next;

	for ( ; brushes ; brushes = next)
	{
		next = brushes->next;

		FreeBrush (brushes);
	}
}

/*
==================
CopyBrush

Duplicates the brush, the sides, and the windings
==================
*/
#line 137
bspbrush_t *CopyBrush (bspbrush_t *brush)
{
	bspbrush_t *newbrush;
	int			size;
	int			i;

	assert( brush->collisionSideCount == 0 );
	assert( brush->collisionSides == NULL );

	size = (int)&(((bspbrush_t *)0)->sides[brush->sideCount]);

	newbrush = AllocBrush (brush->sideCount);
	memcpy (newbrush, brush, size);

	for (i=0 ; i<brush->sideCount ; i++)
	{
		if (brush->sides[i].winding)
			newbrush->sides[i].winding = CopyWinding (brush->sides[i].winding);
	}

	return newbrush;
}

/*
==================
CopyBrushCollisionSides

Duplicates the brush with its collision sides as the sides
==================
*/
#line 162
bspbrush_t *CopyBrushCollisionSides( bspbrush_t *brush )
{
	bspbrush_t *newbrush;
	int			i;

	assert( brush->collisionSideCount != 0 );
	assert( brush->collisionSides != NULL );

	newbrush = AllocBrush( brush->collisionSideCount );
	memcpy( newbrush, brush, (int)&(((bspbrush_t *)0)->sides[0]) );

	for ( i = 0 ; i < brush->collisionSideCount ; i++ )
	{
		newbrush->sides[i] = brush->collisionSides[i];
		if ( brush->collisionSides[i].winding )
			newbrush->sides[i].winding = CopyWinding( brush->collisionSides[i].winding );
	}
	newbrush->sideCount = brush->collisionSideCount;

	return newbrush;
}


/*
==================
BoundBrush

Sets the mins/maxs based on the windings
returns false if the brush doesn't enclose a valid volume
==================
*/
qboolean BoundBrush (bspbrush_t *brush)
{
	int			i, j;
	winding_t	*w;

	ClearBounds (brush->mins, brush->maxs);
	for (i=0 ; i<brush->sideCount ; i++)
	{
		w = brush->sides[i].winding;
		if (!w)
			continue;
		for (j=0 ; j<w->numpoints ; j++)
			AddPointToBounds (w->p[j], brush->mins, brush->maxs);
	}

	for (i=0 ; i<3 ; i++) {
		if (brush->mins[i] < MIN_WORLD_COORD || brush->maxs[i] > MAX_WORLD_COORD
			|| brush->mins[i] >= brush->maxs[i] ) {
			return qfalse;
		}
	}

	return qtrue;
}

/*
==================
ExpandPlaneForCapsule
==================
*/
static void ExpandPlaneForCapsule( const plane_t *plane, float capsuleRadius, float capsuleOffsetZ, vec4_t expanded )
{
	Vec3Copy( plane->normal, expanded );
	expanded[3] = fabs( capsuleOffsetZ * plane->normal[2] ) + plane->dist + capsuleRadius;
}

/*
==================
AddBrushPoint
==================
*/
static int AddBrushPoint( bspbrush_t *brush, float capsuleRadius, float capsuleOffsetZ, const int *planenums, const vec3_t xyz, int pointCount )
{
	int			i;
	int			planenum;
	plane_t		*plane;

	for ( i = 0; i < brush->sideCount; i++ )
	{
		if ( brush->sides[i].bevel )
			continue;
		planenum = brush->sides[i].planenum;
		if ( planenum == planenums[0] || planenum == planenums[1] || planenum == planenums[2] )
			continue;
		plane = &mapplanes[planenum];
		if ( Vec3Dot( plane->normal, xyz ) - plane->dist > 0.1f )
			return pointCount;
	}

	if ( pointCount == MAX_BRUSH_POINTS )
		Error( "More than %i points from plane intersections on %i-sided brush\n", pointCount, brush->sideCount );
	Vec3Copy( xyz, brushPoints.brush[pointCount].xyz );
	brushPoints.brush[pointCount].planenums[0] = planenums[0];
	brushPoints.brush[pointCount].planenums[1] = planenums[1];
	brushPoints.brush[pointCount].planenums[2] = planenums[2];
	return pointCount + 1;
}

/*
==================
FindCapsulePoint
==================
*/
static int FindCapsulePoint( const capsulePoint_t *points, int pointCount, const vec3_t xyz )
{
	int		pointIndex;

	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		if ( Vec3CompareEpsilon( xyz, points[pointIndex].xyz ) )
			break;
	}
	return pointIndex;
}

/*
==================
AddCapsulePoint
==================
*/
#line 278
static int AddCapsulePoint( bspbrush_t *brush, float capsuleRadius, float capsuleOffsetZ, const int *planenums, const vec3_t xyz, int pointCount )
{
	float			expandXY, expandZ;
	int				pointIndex;
	capsulePoint_t	*point;
	int				sideIndex;
	int				arrayIndex;
	unsigned int	bitMask;
	vec4_t			plane;
	float			dist;

	if ( pointCount == MAX_BRUSH_POINTS )
		Error( "More than %i points from plane intersections on %i-sided brush\n", pointCount, brush->sideCount );

	expandXY = capsuleRadius + 0.1f;
	expandZ = expandXY + capsuleOffsetZ;
	if ( ( brush->mins[0] - expandXY ) > xyz[0] || ( brush->maxs[0] + expandXY ) < xyz[0]
		|| ( brush->mins[1] - expandXY ) > xyz[1] || ( brush->maxs[1] + expandXY ) < xyz[1]
		|| ( brush->mins[2] - expandZ ) > xyz[2] || ( brush->maxs[2] + expandZ ) < xyz[2] )
		return pointCount;

	pointIndex = FindCapsulePoint( brushPoints.capsule, pointCount, xyz );
	point = &brushPoints.capsule[pointIndex];
	if ( pointIndex < pointCount )
		return pointCount;

	memset( point, 0, sizeof( *point ) );
	Vec3Copy( xyz, point->xyz );
	pointCount++;

	arrayIndex = 0;
	bitMask = 1;
	for ( sideIndex = 0; sideIndex < brush->sideCount; sideIndex++ )
	{
		if ( brush->sides[sideIndex].planenum != planenums[0] && brush->sides[sideIndex].planenum != planenums[1] && brush->sides[sideIndex].planenum != planenums[2] )
		{
			ExpandPlaneForCapsule( &mapplanes[brush->sides[sideIndex].planenum], capsuleRadius, capsuleOffsetZ, plane );
			dist = Vec3Dot( plane, xyz ) - plane[3];
			assert( arrayIndex == (sideIndex >> 5) );
			assert( bitMask == (1 << (sideIndex & 31)) );
			if ( dist > 0.1f )
			{
				if ( !( point->frontBits[arrayIndex] & bitMask ) )
				{
					point->frontBits[arrayIndex] |= bitMask;
					point->frontCount++;
				}
			}
			else if ( dist < -0.1f )
			{
				point->backBits[arrayIndex] |= bitMask;
			}
		}
		bitMask <<= 1;
		if ( !bitMask )
		{
			bitMask = 1;
			arrayIndex++;
		}
	}
	return pointCount;
}

/*
==================
BrushToPoints

Intersects every triple of (expanded) brush planes and passes the points to the callback
==================
*/
#line 347
static int BrushToPoints( bspbrush_t *brush, side_t *sides, int sideCount, float capsuleRadius, float capsuleOffsetZ, qboolean skipBevels, brushPointCallback_t callback )
{
	int			sideIndex[3];
	int			planenums[3];
	vec4_t		planes[3];
	const float	*planePtrs[3];
	vec3_t		xyz;
	int			pointCount;
	assert( &mapplanes[0].normal[3] == &mapplanes[0].dist );
	assert( capsuleRadius >= 0.0f );
	assert( capsuleOffsetZ >= 0.0f );

	planePtrs[0] = planes[0];
	planePtrs[1] = planes[1];
	planePtrs[2] = planes[2];

	pointCount = 0;
	for ( sideIndex[0] = 0; sideIndex[0] < sideCount - 2; sideIndex[0]++ )
	{
		if ( skipBevels && sides[sideIndex[0]].bevel )
			continue;
		planenums[0] = sides[sideIndex[0]].planenum;
		ExpandPlaneForCapsule( &mapplanes[planenums[0]], capsuleRadius, capsuleOffsetZ, planes[0] );
		for ( sideIndex[1] = sideIndex[0] + 1; sideIndex[1] < sideCount - 1; sideIndex[1]++ )
		{
			if ( skipBevels && sides[sideIndex[1]].bevel )
				continue;
			planenums[1] = sides[sideIndex[1]].planenum;
			if ( planenums[1] == planenums[0] )
				continue;
			ExpandPlaneForCapsule( &mapplanes[planenums[1]], capsuleRadius, capsuleOffsetZ, planes[1] );
			for ( sideIndex[2] = sideIndex[1] + 1; sideIndex[2] < sideCount; sideIndex[2]++ )
			{
				if ( skipBevels && sides[sideIndex[2]].bevel )
					continue;
				planenums[2] = sides[sideIndex[2]].planenum;
				if ( planenums[2] == planenums[1] || planenums[2] == planenums[0] )
					continue;
				ExpandPlaneForCapsule( &mapplanes[planenums[2]], capsuleRadius, capsuleOffsetZ, planes[2] );
				if ( IntersectPlanes( planePtrs, xyz ) )
				{
					SnapPointToIntersectingPlanes( planePtrs, xyz, 0.25f, 0.01f );
					pointCount = callback( brush, capsuleRadius, capsuleOffsetZ, planenums, xyz, pointCount );
				}
			}
		}
	}
	return pointCount;
}

/*
==================
PointInList
==================
*/
static qboolean PointInList( const vec3_t *points, int pointCount, const vec3_t xyz )
{
	int		i;

	for ( i = 0; i < pointCount; i++ )
	{
		if ( Vec3CompareCustomEpsilon( points[i], xyz, 0.1f ) )
			return qtrue;
	}
	return qfalse;
}

/*
==================
GetPlanePoints
==================
*/
static int GetPlanePoints( int planenum, const brushPoint_t *points, int pointCount, vec3_t *planePoints, int maxPoints )
{
	int		i;
	int		planePointCount;

	planePointCount = 0;
	for ( i = 0; i < pointCount; i++ )
	{
		if ( planenum != points[i].planenums[0] && planenum != points[i].planenums[1] && planenum != points[i].planenums[2] )
			continue;
		if ( PointInList( planePoints, planePointCount, points[i].xyz ) )
			continue;
		if ( planePointCount == maxPoints )
			Error( "Winding point limit (%i) exceeded on brush face", maxPoints );
		Vec3Copy( points[i].xyz, planePoints[planePointCount] );
		planePointCount++;
	}
	return planePointCount;
}

/*
==================
GetProjectionAxes

The two axes of the plane's 2D projection (the major axis of the normal is dropped)
==================
*/
static void GetProjectionAxes( const vec3_t normal, int *i, int *j )
{
	int		axis;

	axis = 0;
	if ( fabs( normal[0] ) < fabs( normal[1] ) )
		axis = 1;
	if ( fabs( normal[axis] ) < fabs( normal[2] ) )
		axis = 2;

	*i = ~axis & 1;
	*j = ~axis & 2;
}

/*
==================
TriangleArea2D

Twice the signed area of the projected triangle
==================
*/
static float TriangleArea2D( const vec3_t a, const vec3_t b, const vec3_t c, int i, int j )
{
	return a[i] * ( c[j] - b[j] ) + b[i] * ( a[j] - c[j] ) + c[i] * ( b[j] - a[j] );
}

/*
==================
ExtendWindingEdge

The point is collinear with the edge index0 -> index1; move the nearer end point out to it
==================
*/
#line 456
static void ExtendWindingEdge( winding_t *w, const vec3_t point, int i, int j, int index0, int index1 )
{
	float	deltaI, deltaJ;
	float	delta;
	int		axis;

	assert( w->p[index0][i] != w->p[index1][i] || w->p[index0][j] != w->p[index1][j] );

	deltaI = w->p[index1][i] - w->p[index0][i];
	deltaJ = w->p[index1][j] - w->p[index0][j];
	if ( fabs( deltaI ) >= fabs( deltaJ ) )
	{
		axis = i;
		delta = deltaI;
	}
	else
	{
		axis = j;
		delta = deltaJ;
	}

	if ( delta > 0 )
	{
		assert( w->p[index0][axis] < w->p[index1][axis] );
		if ( point[axis] < w->p[index0][axis] )
			Vec3Copy( point, w->p[index0] );
		else if ( point[axis] > w->p[index1][axis] )
			Vec3Copy( point, w->p[index1] );
	}
	else
	{
		assert( w->p[index0][axis] > w->p[index1][axis] );
		if ( point[axis] > w->p[index0][axis] )
			Vec3Copy( point, w->p[index0] );
		else if ( point[axis] < w->p[index1][axis] )
			Vec3Copy( point, w->p[index1] );
	}
}

/*
==================
AddPointToWinding2D

Adds a point to a convex winding, working in the 2D projection given by i and j
==================
*/
#line 498
static void AddPointToWinding2D( const vec3_t point, winding_t *w, int i, int j )
{
	int		bestIndex;
	float	bestArea;
	int		k, prev;
	float	area;

	bestIndex = -1;
	bestArea = FLT_MAX;
	for ( prev = w->numpoints - 1, k = 0; k < w->numpoints; prev = k, k++ )
	{
		area = TriangleArea2D( w->p[prev], point, w->p[k], i, j );
		if ( bestArea > area )
		{
			bestArea = area;
			bestIndex = k;
		}
	}
	assert( bestIndex >= 0 );

	if ( bestArea >= -0.001f )
	{
		if ( bestArea <= 0.001f )
			ExtendWindingEdge( w, point, i, j, ( w->numpoints + bestIndex - 1 ) % w->numpoints, bestIndex );
	}
	else
	{
		memmove( w->p[bestIndex + 1], w->p[bestIndex], ( w->numpoints - bestIndex ) * sizeof( vec3_t ) );
		Vec3Copy( point, w->p[bestIndex] );
		w->numpoints++;
	}
}

/*
==================
WindingFromBrushPoints
==================
*/
#line 531
static winding_t *WindingFromBrushPoints( const brushPoint_t *points, int planenum, int pointCount )
{
	vec3_t		planePoints[1024];
	int			planePointCount;
	const float	*normal;
	int			i, j;
	winding_t	*w;
	int			k;
	int			index0, index1, index2;
	vec4_t		plane;
	winding_t	*reversed;

	planePointCount = GetPlanePoints( planenum, points, pointCount, planePoints, 1024 );
	if ( planePointCount < 3 )
		return NULL;

	GetProjectionAxes( mapplanes[planenum].normal, &i, &j );

	w = AllocWinding( planePointCount );
	sanityCheck( w->numpoints == 0 );
	Vec3Copy( planePoints[0], w->p[0] );
	Vec3Copy( planePoints[1], w->p[1] );
	w->numpoints = 2;
	for ( k = 2; k < planePointCount; k++ )
		AddPointToWinding2D( planePoints[k], w, i, j );

	normal = mapplanes[planenum].normal;
	if ( WindingLargestTriangle( w, normal, &index0, &index1, &index2 ) < 0.001f )
	{
		FreeWinding( w );
		return NULL;
	}
	PlaneFromPoints( plane, w->p[index0], w->p[index1], w->p[index2] );
	if ( Vec3Dot( plane, normal ) < 0 )
	{
		reversed = ReverseWinding( w );
		FreeWinding( w );
		w = reversed;
	}
	return w;
}

/*
==================
CreateBrushWindings

makes basewindigs for sides and mins / maxs for the brush
returns false if the brush doesn't enclose a valid volume
==================
*/
#line 579
qboolean CreateBrushWindings( bspbrush_t *brush )
{
	int		pointCount;
	int		sideIndex;

	pointCount = BrushToPoints( brush, brush->sides, brush->sideCount, 0, 0, qtrue, AddBrushPoint );
	if ( pointCount < 4 )
		return qfalse;
	for ( sideIndex = 0; sideIndex < brush->sideCount; sideIndex++ )
	{
		assert( brush->sides[sideIndex].winding == NULL );
		if ( brush->sides[sideIndex].bevel )
			continue;
		brush->sides[sideIndex].winding = WindingFromBrushPoints( brushPoints.brush, brush->sides[sideIndex].planenum, pointCount );
		CheckWindingPlane( brush->sides[sideIndex].winding, mapplanes[brush->sides[sideIndex].planenum].normal, mapplanes[brush->sides[sideIndex].planenum].dist );
	}
	return BoundBrush( brush );
}

/*
==================
BrushVolume

==================
*/
vec_t BrushVolume (bspbrush_t *brush)
{
	int			i;
	winding_t	*w;
	vec3_t		corner;
	vec_t		d, area, volume;
	plane_t		*plane;

	if (!brush)
		return 0;

	// grab the first valid point as the corner

	w = NULL;
	for (i=0 ; i<brush->sideCount ; i++)
	{
		w = brush->sides[i].winding;
		if (w)
			break;
	}
	if (!w)
		return 0;
	Vec3Copy(w->p[0], corner);

	// make tetrahedrons to all other faces

	volume = 0;
	for ( ; i<brush->sideCount ; i++)
	{
		w = brush->sides[i].winding;
		if (!w)
			continue;
		plane = &mapplanes[brush->sides[i].planenum];
		d = -(Vec3Dot(corner, plane->normal) - plane->dist);
		area = WindingArea (w);
		volume += d*area;
	}

	volume /= 3;
	return volume;
}


/*
==================
WriteBspBrushMap
==================
*/
void WriteBspBrushMap (char *name, bspbrush_t *list)
{
	FILE	*f;
	side_t	*s;
	int		i;
	winding_t	*w;

	_printf ("writing %s\n", name);
	f = fopen (name, "wb");
	if (!f)
		Error ("Can't write %s\b", name);

	fprintf (f, "{\n\"classname\" \"worldspawn\"\n");

	for ( ; list ; list=list->next )
	{
		fprintf (f, "{\n");
		for (i=0,s=list->sides ; i<list->sideCount ; i++,s++)
		{
			w = BaseWindingForPlane (mapplanes[s->planenum].normal, mapplanes[s->planenum].dist);

			fprintf (f,"( %i %i %i ) ", (int)w->p[0][0], (int)w->p[0][1], (int)w->p[0][2]);
			fprintf (f,"( %i %i %i ) ", (int)w->p[1][0], (int)w->p[1][1], (int)w->p[1][2]);
			fprintf (f,"( %i %i %i ) ", (int)w->p[2][0], (int)w->p[2][1], (int)w->p[2][2]);

			fprintf (f, "%s 0 0 0 1 1\n", s->shaderInfo->shader );
			FreeWinding (w);
		}
		fprintf (f, "}\n");
	}
	fprintf (f, "}\n");

	fclose (f);

}

/*
================
FilterBrushIntoTree_r
================
*/
int FilterBrushIntoTree_r( bspbrush_t *b, node_t *node ) {
	bspbrush_t		*front, *back;
	int				c;

	if ( !b ) {
		return 0;
	}

	// add it to the leaf list
	if ( node->planenum == PLANENUM_LEAF ) {
		b->next = node->brushlist;
		node->brushlist = b;

		// classify the leaf by the structural brush
		if ( !b->detail ) {
			if ( b->opaque ) {
				node->opaque = qtrue;
			}
		}

		return 1;
	}

	// split it by the node plane
	SplitBrush ( b, node->planenum, &front, &back );
	FreeBrush( b );

	c = 0;
	c += FilterBrushIntoTree_r( front, node->children[0] );
	c += FilterBrushIntoTree_r( back, node->children[1] );

	return c;
}

//============================================================

/*
==================
FilterDetailBrushesIntoTree
==================
*/
void FilterDetailBrushesIntoTree( entity_t *e, tree_t *tree ) {
	bspbrush_t			*b, *newb;
	int					r;
	int					c_unique, c_clusters;
	int					i;

	qprintf( "----- FilterDetailBrushesIntoTree -----\n");

	c_unique = 0;
	c_clusters = 0;
	for ( b = e->brushes ; b ; b = b->next ) {
		if ( !b->detail ) {
			continue;
		}
		c_unique++;
		newb = CopyBrush( b );
		r = FilterBrushIntoTree_r( newb, tree->headnode );
		c_clusters += r;

		// mark all sides as visible so drawsurfs are created
		if ( r ) {
			for ( i = 0 ; i < b->sideCount ; i++ ) {
				if ( b->sides[i].winding ) {
					b->sides[i].visible = qtrue;
				}
			}
		}
	}

	qprintf( "%5i detail brushes\n", c_unique );
	qprintf( "%5i cluster references\n", c_clusters );
}

/*
================
FilterStructuralBrushesIntoTree
================
*/
void FilterStructuralBrushesIntoTree( entity_t *e, tree_t *tree ) {
	bspbrush_t			*b, *newb;
	int					r;
	int					c_unique, c_clusters;
	int					i;

	qprintf( "----- FilterStructuralBrushesIntoTree -----\n");

	c_unique = 0;
	c_clusters = 0;
	for ( b = e->brushes ; b ; b = b->next ) {
		if ( b->detail ) {
			continue;
		}
		c_unique++;
		newb = CopyBrush( b );
		r = FilterBrushIntoTree_r( newb, tree->headnode );
		c_clusters += r;

		// mark all sides as visible so drawsurfs are created
		if ( r ) {
			for ( i = 0 ; i < b->sideCount ; i++ ) {
				if ( b->sides[i].winding ) {
					b->sides[i].visible = qtrue;
				}
			}
		}
	}

	qprintf( "%5i structural brushes\n", c_unique );
	qprintf( "%5i cluster references\n", c_clusters );
}


//=====================================================================================


/*
================
AllocTree
================
*/
tree_t *AllocTree (void)
{
	tree_t	*tree;

	tree = malloc(sizeof(*tree));
	memset (tree, 0, sizeof(*tree));
	ClearBounds (tree->mins, tree->maxs);

	return tree;
}


/*
================
AllocNode
================
*/
node_t *AllocNode (void)
{
	node_t	*node;

	node = malloc(sizeof(*node));
	memset (node, 0, sizeof(*node));

	return node;
}

/*
=====================
WindingIsTiny
=====================
*/
qboolean WindingIsTiny (winding_t *w)
{
/*
	if (WindingArea (w) < 1)
		return qtrue;
	return qfalse;
*/
	int		i, j;
	vec_t	len;
	vec3_t	delta;
	int		edges;

	edges = 0;
	for (i=0 ; i<w->numpoints ; i++)
	{
		j = i == w->numpoints - 1 ? 0 : i+1;
		Vec3Sub(w->p[j], w->p[i], delta);
		len = Vec3Length( delta );
		if (len > EDGE_LENGTH)
		{
			if (++edges == 3)
				return qfalse;
		}
	}
	return qtrue;
}


qboolean WindingIsHuge (winding_t *w)
{
	int		i, j;

	for (i=0 ; i<w->numpoints ; i++)
	{
		for (j=0 ; j<3 ; j++)
			if (w->p[i][j] <= MIN_WORLD_COORD || w->p[i][j] >= MAX_WORLD_COORD)
				return qtrue;
	}
	return qfalse;
}

int BrushMostlyOnSide (bspbrush_t *brush, plane_t *plane)
{
	int			i, j;
	winding_t	*w;
	vec_t		d, max;
	int			side;

	max = 0;
	side = PSIDE_FRONT;
	for (i=0 ; i<brush->sideCount ; i++)
	{
		w = brush->sides[i].winding;
		if (!w)
			continue;
		for (j=0 ; j<w->numpoints ; j++)
		{
			d = Vec3Dot(w->p[j], plane->normal) - plane->dist;
			if (d > max)
			{
				max = d;
				side = PSIDE_FRONT;
			}
			if (-d > max)
			{
				max = -d;
				side = PSIDE_BACK;
			}
		}
	}
	return side;
}


/*
================
SplitBrush
================
*/
void SplitBrush (bspbrush_t *brush, int planenum,
	bspbrush_t **front, bspbrush_t **back)
{
	bspbrush_t	*b[2];
	int			i, j;
	winding_t	*w, *cw[2], *midwinding;
	plane_t		*plane, *plane2;
	side_t		*s, *cs;
	float		d, d_front, d_back;

	*front = *back = NULL;
	plane = &mapplanes[planenum];

	// check all points
	d_front = d_back = 0;
	for (i=0 ; i<brush->sideCount ; i++)
	{
		w = brush->sides[i].winding;
		if (!w)
			continue;
		for (j=0 ; j<w->numpoints ; j++)
		{
			d = Vec3Dot(w->p[j], plane->normal) - plane->dist;
			if (d > 0 && d > d_front)
				d_front = d;
			if (d < 0 && d < d_back)
				d_back = d;
		}
	}
	if (d_front < 0.1) // PLANESIDE_EPSILON)
	{	// only on back
		*back = CopyBrush (brush);
		return;
	}
	if (d_back > -0.1) // PLANESIDE_EPSILON)
	{	// only on front
		*front = CopyBrush (brush);
		return;
	}

	// create a new winding from the split plane

	w = BaseWindingForPlane (plane->normal, plane->dist);
	for (i=0 ; i<brush->sideCount && w ; i++)
	{
		plane2 = &mapplanes[brush->sides[i].planenum ^ 1];
		ChopWindingInPlace (&w, plane2->normal, plane2->dist, 0); // PLANESIDE_EPSILON);
	}

	if (!w || WindingIsTiny (w) )
	{	// the brush isn't really split
		int		side;

		side = BrushMostlyOnSide (brush, plane);
		if (side == PSIDE_FRONT)
			*front = CopyBrush (brush);
		if (side == PSIDE_BACK)
			*back = CopyBrush (brush);
		return;
	}

	if (WindingIsHuge (w))
	{
		qprintf ("WARNING: huge winding\n");
	}

	midwinding = w;

	// split it for real

	for (i=0 ; i<2 ; i++)
	{
		b[i] = AllocBrush (brush->sideCount+1);
		memcpy( b[i], brush, sizeof( bspbrush_t ) - sizeof( brush->sides ) );
		b[i]->sideCount = 0;
		b[i]->next = NULL;
		b[i]->original = brush->original;
	}

	// split all the current windings

	for (i=0 ; i<brush->sideCount ; i++)
	{
		s = &brush->sides[i];
		w = s->winding;
		if (!w)
			continue;
		ClipWindingEpsilon (w, plane->normal, plane->dist,
			0 /*PLANESIDE_EPSILON*/, &cw[0], &cw[1], qfalse);
		for (j=0 ; j<2 ; j++)
		{
			if (!cw[j])
				continue;
/*
			if (WindingIsTiny (cw[j]))
			{
				FreeWinding (cw[j]);
				continue;
			}
*/
			cs = &b[j]->sides[b[j]->sideCount];
			b[j]->sideCount++;
			*cs = *s;
			cs->winding = cw[j];
		}
	}

	// see if we have valid polygons on both sides

	for (i=0 ; i<2 ; i++)
	{
		BoundBrush (b[i]);
		for (j=0 ; j<3 ; j++)
		{
			if (b[i]->mins[j] < MIN_WORLD_COORD || b[i]->maxs[j] > MAX_WORLD_COORD)
			{
				qprintf ("bogus brush after clip\n");
				break;
			}
		}

		if (b[i]->sideCount < 3 || j < 3)
		{
			FreeBrush (b[i]);
			b[i] = NULL;
		}
	}

	if ( !(b[0] && b[1]) )
	{
		if (!b[0] && !b[1])
			qprintf ("split removed brush\n");
		else
			qprintf ("split not on both sides\n");
		if (b[0])
		{
			FreeBrush (b[0]);
			*front = CopyBrush (brush);
		}
		if (b[1])
		{
			FreeBrush (b[1]);
			*back = CopyBrush (brush);
		}
		return;
	}

	// add the midwinding to both sides
	for (i=0 ; i<2 ; i++)
	{
		cs = &b[i]->sides[b[i]->sideCount];
		b[i]->sideCount++;

		cs->planenum = planenum^i^1;
		cs->shaderInfo = NULL;
		cs->lightmapInfo = NULL;
		if (i==0)
			cs->winding = CopyWinding (midwinding);
		else
			cs->winding = midwinding;
	}

{
	vec_t	v1;
	int		i;

	for (i=0 ; i<2 ; i++)
	{
		v1 = BrushVolume (b[i]);
		if (v1 < 1.0)
		{
			FreeBrush (b[i]);
			b[i] = NULL;
//			qprintf ("tiny volume after clip\n");
		}
	}
}

	*front = b[0];
	*back = b[1];
}

/*
==================
BrushOnPlaneSide
==================
*/
#line 1136
int BrushOnPlaneSide( bspbrush_t *brush, const vec3_t normal, float dist, float epsilon )
{
	int			i, j;
	winding_t	*w;
	float		d;
	qboolean	anyFront, anyBack;
	qboolean	onPlane;

	anyFront = qfalse;
	anyBack = qfalse;
	for ( i = 0; i < brush->sideCount; i++ )
	{
		w = brush->sides[i].winding;
		if ( !w )
			continue;
		assert( w->numpoints );

		onPlane = qtrue;
		for ( j = 0; j < w->numpoints; j++ )
		{
			d = Vec3Dot( w->p[j], normal ) - dist;
			if ( d > epsilon )
			{
				if ( anyBack )
					return SIDE_CROSS;
				anyFront = qtrue;
				onPlane = qfalse;
			}
			else if ( d < -epsilon )
			{
				if ( anyFront )
					return SIDE_CROSS;
				anyBack = qtrue;
				onPlane = qfalse;
			}
		}
		if ( onPlane )
			return SIDE_ON;
	}

	assertWithInt( anyFront || anyBack, brush->sideCount );
	return anyFront ? SIDE_FRONT : SIDE_BACK;
}

/*
==================
BrushContainsPoints
==================
*/
static qboolean BrushContainsPoints( bspbrush_t *brush, int pointCount, float capsuleRadius, float capsuleOffsetZ, const vec3_t *points )
{
	int		sideIndex;
	int		pointIndex;
	vec4_t	plane;

	for ( sideIndex = 0; sideIndex < brush->sideCount; sideIndex++ )
	{
		if ( brush->sides[sideIndex].bevel )
			continue;
		ExpandPlaneForCapsule( &mapplanes[brush->sides[sideIndex].planenum], capsuleRadius, capsuleOffsetZ, plane );
		for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
		{
			if ( Vec3Dot( plane, points[pointIndex] ) - plane[3] > 0.1f )
				return qfalse;
		}
	}
	return qtrue;
}

/*
==================
NeighborsContainSidePoints
==================
*/
#line 1212
static qboolean NeighborsContainSidePoints( int sideIndex, int pointCount, float capsuleRadius, float capsuleOffsetZ, bspbrush_t **neighbors, int neighborCount )
{
	vec3_t			newBrushPts[MAX_BRUSH_POINTS];
	int				newBrushPtCount;
	int				arrayIndex;
	unsigned int	bitMask;
	int				pointIndex;
	int				neighborIndex;

	arrayIndex = sideIndex >> 5;
	bitMask = 1 << ( sideIndex & 31 );
	newBrushPtCount = 0;
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		if ( brushPoints.capsule[pointIndex].backBits[arrayIndex] & bitMask )
			continue;
		if ( brushPoints.capsule[pointIndex].frontCount > 1 )
			continue;
		if ( brushPoints.capsule[pointIndex].frontCount && !( brushPoints.capsule[pointIndex].frontBits[arrayIndex] & bitMask ) )
			continue;
		assert( newBrushPtCount < ARRAY_COUNT( newBrushPts ) );
		Vec3Copy( brushPoints.capsule[pointIndex].xyz, newBrushPts[newBrushPtCount] );
		newBrushPtCount++;
	}

	for ( neighborIndex = 0; neighborIndex < neighborCount; neighborIndex++ )
	{
		if ( BrushContainsPoints( neighbors[neighborIndex], newBrushPtCount, capsuleRadius, capsuleOffsetZ, newBrushPts ) )
			return qtrue;
	}
	return qfalse;
}

/*
==================
CountPointsCulled
==================
*/
static void CountPointsCulled( int *totalPointsCulled, int *soloPointsCulled, int sideCount, int pointCount )
{
	int				pointIndex;
	int				sideIndex;
	capsulePoint_t	*point;

	memset( soloPointsCulled, 0, sideCount * sizeof( int ) );
	memset( totalPointsCulled, 0, sideCount * sizeof( int ) );
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		point = &brushPoints.capsule[pointIndex];
		if ( !point->frontCount )
			continue;
		for ( sideIndex = 0; sideIndex < sideCount; sideIndex++ )
		{
			if ( point->frontBits[sideIndex >> 5] & ( 1 << ( sideIndex & 31 ) ) )
			{
				totalPointsCulled[sideIndex]++;
				if ( point->frontCount == 1 )
				{
					soloPointsCulled[sideIndex]++;
					break;
				}
			}
		}
	}
}

/*
==================
CullSidePoints
==================
*/
#line 1281
static void CullSidePoints( int pointCount, int culledSideIndex, int *soloPointsCulled, int *totalPointsCulled, int sideCount )
{
	int				pointIndex;
	int				sideIndex;
	int				arrayIndex;
	unsigned int	bitMask;
	capsulePoint_t	*point;

	arrayIndex = culledSideIndex >> 5;
	bitMask = 1 << ( culledSideIndex & 31 );
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		point = &brushPoints.capsule[pointIndex];
		if ( !point->frontCount )
			continue;
		if ( !( point->frontBits[arrayIndex] & bitMask ) )
			continue;
		point->frontBits[arrayIndex] &= ~bitMask;
		point->frontCount--;
		totalPointsCulled[culledSideIndex]--;
		if ( !point->frontCount )
		{
			soloPointsCulled[culledSideIndex]--;
		}
		else if ( point->frontCount == 1 )
		{
			for ( sideIndex = 0; sideIndex < sideCount; sideIndex++ )
			{
				if ( point->frontBits[sideIndex >> 5] & ( 1 << ( sideIndex & 31 ) ) )
				{
					soloPointsCulled[sideIndex]++;
					break;
				}
			}
		}
	}
	sanityCheck( soloPointsCulled[culledSideIndex] == 0 );
	sanityCheck( totalPointsCulled[culledSideIndex] == 0 );
}

/*
==================
NextSideToCull
==================
*/
#line 1324
static int NextSideToCull( const int *soloPointsCulled, int sideIndex, int sideCount )
{
	for ( sideIndex++; sideIndex < sideCount; sideIndex++ )
	{
		assert( soloPointsCulled[sideIndex] >= 0 );
		if ( soloPointsCulled[sideIndex] > 0 )
			return sideIndex;
	}
	return -1;
}

/*
==================
RemoveRedundantSidesForCapsule
==================
*/
#line 1335
static int RemoveRedundantSidesForCapsule( bspbrush_t *brush, bspbrush_t **neighbors, int neighborCount, float capsuleRadius, float capsuleOffsetZ, char pass, char *sideRedundantCount )
{
	int		ptCount;
	int		totalPointsCulled[MAX_COLLISION_SIDES];
	int		soloPointsCulled[MAX_COLLISION_SIDES];
	int		sideCount;
	int		sideIndex;
	int		redundantCount;

	ptCount = BrushToPoints( brush, brush->collisionSides, brush->collisionSideCount, capsuleRadius, capsuleOffsetZ, qfalse, AddCapsulePoint );
	assertWithInt( ptCount >= 4, ptCount );

	sideCount = brush->collisionSideCount;
	CountPointsCulled( totalPointsCulled, soloPointsCulled, sideCount, ptCount );
	redundantCount = 0;
	for ( sideIndex = NextSideToCull( soloPointsCulled, FIRST_NON_BBOX_SIDE - 1, sideCount ); sideIndex >= 0; sideIndex = NextSideToCull( soloPointsCulled, sideIndex, brush->collisionSideCount ) )
	{
		if ( sideRedundantCount[sideIndex] != pass )
			continue;
		if ( !NeighborsContainSidePoints( sideIndex, ptCount, capsuleRadius, capsuleOffsetZ, neighbors, neighborCount ) )
			continue;
		redundantCount++;
		sideRedundantCount[sideIndex]++;
		CullSidePoints( ptCount, sideIndex, soloPointsCulled, totalPointsCulled, brush->collisionSideCount );
		sideIndex = FIRST_NON_BBOX_SIDE - 1;
	}
	return redundantCount;
}

/*
==================
RemoveRedundantCollisionSides
==================
*/
#line 1372
static int RemoveRedundantCollisionSides( bspbrush_t *brush, bspbrush_t **neighbors, int neighborCount )
{
	struct
	{
		float	radius;
		float	offsetZ;
	} capsules[2];
	char			sideRedundantCount[MAX_COLLISION_SIDES];
	unsigned char	methodIndex;
	int				redundantCount;
	char			pass;
	int				sideIndex;
	int				usedSideIndex;

	capsules[0].radius = 0.0f;
	capsules[0].offsetZ = 0.0f;
	capsules[1].radius = 15.0f;
	capsules[1].offsetZ = 20.0f;
	memset( sideRedundantCount, 0, brush->collisionSideCount );

	redundantCount = 0;
	pass = 0;
	for ( methodIndex = 0; methodIndex < 2; methodIndex++ )
	{
		if ( !( brushMethod & ( 1 << methodIndex ) ) )
			continue;
		redundantCount = RemoveRedundantSidesForCapsule( brush, neighbors, neighborCount, capsules[methodIndex].radius, capsules[methodIndex].offsetZ, pass, sideRedundantCount );
		if ( !redundantCount )
			return redundantCount;
		pass++;
	}

	if ( brush->collisionSides == brush->sides )
	{
		assertMsg( brush->collisionSideCount == brush->sideCount, va( "%i != %i", brush->collisionSideCount, brush->sideCount ) );
		brush->collisionSides = malloc( brush->collisionSideCount * sizeof( side_t ) );
		memcpy( brush->collisionSides, brush->sides, brush->collisionSideCount * sizeof( side_t ) );
	}

	usedSideIndex = FIRST_NON_BBOX_SIDE;
	for ( sideIndex = FIRST_NON_BBOX_SIDE; sideIndex < brush->collisionSideCount; sideIndex++ )
	{
		if ( sideRedundantCount[sideIndex] == pass )
			continue;
		if ( usedSideIndex != sideIndex )
		{
			sanityCheck( brush->collisionSides != brush->sides );
			sanityCheck( usedSideIndex < sideIndex );
			brush->collisionSides[usedSideIndex] = brush->collisionSides[sideIndex];
		}
		usedSideIndex++;
	}
	sanityCheck( usedSideIndex == brush->collisionSideCount - redundantCount );
	brush->collisionSideCount -= redundantCount;
	c_brushSidesRemoved += redundantCount;
	return redundantCount;
}

/*
==================
AddBevelSide
==================
*/
static void AddBevelSide( int sideIndex, bspbrush_t *brush, bspbrush_t *neighbor )
{
	int			planenum;
	struct shaderInfo_s	*shaderInfo;
	struct shaderInfo_s	*lightmapInfo;
	plane_t		*plane;
	qboolean	addBevel;
	int			i, j;
	winding_t	*w;
	float		d;
	int			onCount;
	side_t		*newSides;

	if ( brush->collisionSideCount == MAX_COLLISION_SIDES )
		return;

	planenum = neighbor->collisionSides[sideIndex].planenum;
	shaderInfo = neighbor->collisionSides[sideIndex].shaderInfo;
	lightmapInfo = neighbor->collisionSides[sideIndex].lightmapInfo;
	plane = &mapplanes[planenum];
	addBevel = qfalse;
	for ( i = 0; i < brush->sideCount; i++ )
	{
		if ( ( brush->sides[i].planenum ^ planenum ) <= 1 )
			return;
		w = brush->sides[i].winding;
		if ( !w )
			continue;
		onCount = 0;
		for ( j = 0; j < w->numpoints; j++ )
		{
			d = Vec3Dot( w->p[j], plane->normal ) - plane->dist;
			if ( d > 0.1f )
				return;
			if ( d > -0.1f )
				onCount++;
		}
		if ( onCount < 2 )
			continue;
		if ( onCount == w->numpoints )
			return;
		addBevel = qtrue;
	}

	if ( !addBevel )
		return;

	newSides = malloc( ( brush->collisionSideCount + 1 ) * sizeof( side_t ) );
	memcpy( newSides, brush->collisionSides, brush->collisionSideCount * sizeof( side_t ) );
	if ( brush->collisionSides != brush->sides )
		free( brush->collisionSides );
	brush->collisionSides = newSides;
	memset( &brush->collisionSides[brush->collisionSideCount], 0, sizeof( side_t ) );
	brush->collisionSides[brush->collisionSideCount].planenum = planenum;
	brush->collisionSides[brush->collisionSideCount].shaderInfo = shaderInfo;
	brush->collisionSides[brush->collisionSideCount].lightmapInfo = lightmapInfo;
	brush->collisionSides[brush->collisionSideCount].bevel = qtrue;
	brush->collisionSideCount++;
}

/*
==================
AddBrushPairBevels
==================
*/
static void AddBrushPairBevels( bspbrush_t **brushes )
{
	int		i;
	int		sideIndex;

	for ( i = 0; i < 2; i++ )
	{
		for ( sideIndex = FIRST_NON_BBOX_SIDE; sideIndex < brushes[i]->collisionSideCount; sideIndex++ )
			AddBevelSide( sideIndex, brushes[1 - i], brushes[i] );
	}
}

/*
==================
BrushBoundsTouch
==================
*/
static qboolean BrushBoundsTouch( bspbrush_t *b1, bspbrush_t *b2, float epsilon )
{
	int		i;

	for ( i = 0; i < 3; i++ )
	{
		if ( b1->mins[i] > b2->maxs[i] + epsilon || b2->mins[i] > b1->maxs[i] + epsilon )
			return qfalse;
	}
	return qtrue;
}

/*
==================
GetBrushNeighbors
==================
*/
#line 1550
static int GetBrushNeighbors( entity_t *e, bspbrush_t *refBrush, bspbrush_t **neighbors, int neighborLimit )
{
	int			neighborCount;
	bspbrush_t	*brush;

	assert( refBrush );
	assert( e );
	assert( neighbors );
	assert( neighborLimit > 0 );

	neighborCount = 0;

	for ( brush = e->brushes; brush; brush = brush->next )
	{
		if ( brush->contents != refBrush->contents )
			continue;
		if ( !BrushBoundsTouch( refBrush, brush, -0.1f ) )
			continue;
		if ( brush == refBrush )
			continue;

		assert( neighborCount < neighborLimit );
		neighbors[neighborCount++] = brush;
		if ( neighborCount == neighborLimit )
			break;
	}
	return neighborCount;
}

/*
==================
AddBrushNeighborBevels
==================
*/
#line 1591
void AddBrushNeighborBevels( entity_t *e, tree_t *tree )
{
	double		start, end;
	bspbrush_t	*brushes[2];
	bspbrush_t	*neighbors[256];
	int			neighborCount;

	start = I_FloatTime();
	if ( !entity_num )
		printf( "Adding brush neighbor bevels...\n" );
	for ( brushes[1] = e->brushes; brushes[1]; brushes[1] = brushes[1]->next )
	{
		brushes[1]->collisionSideCount = brushes[1]->sideCount;
		brushes[1]->collisionSides = brushes[1]->sides;
		if ( brushes[1]->noBspOutput )
			continue;
		for ( brushes[0] = e->brushes; brushes[0] != brushes[1]; brushes[0] = brushes[0]->next )
		{
			assert( brushes[0] );

			if ( brushes[0]->noBspOutput )
				continue;
			if ( !BrushBoundsTouch( brushes[0], brushes[1], -0.1f ) )
				continue;

			AddBrushPairBevels( brushes );
		}
	}

	if ( !entity_num )
		printf( "Removing redundant brush collision planes...\n" );

	for ( brushes[0] = e->brushes; brushes[0]; brushes[0] = brushes[0]->next )
	{
		assert( brushes[0]->collisionSideCount >= FIRST_NON_BBOX_SIDE );
		if ( brushes[0]->noBspOutput )
			continue;
		if ( brushes[0]->collisionSideCount == FIRST_NON_BBOX_SIDE )
			continue;

		neighborCount = GetBrushNeighbors( e, brushes[0], neighbors, ARRAY_COUNT( neighbors ) );
		if ( !neighborCount )
			continue;

		RemoveRedundantCollisionSides( brushes[0], neighbors, neighborCount );
		assert( brushes[0]->collisionSideCount >= FIRST_NON_BBOX_SIDE );
	}

	end = I_FloatTime();
	if ( !entity_num )
	{
		printf( "removed %i brush sides\n", c_brushSidesRemoved );
		printf( "elapsed time %.0f seconds\n", end - start );
	}
}
