#include "cmdlib.h"
#include <float.h>
#include "mathlib.h"

#include "polylib.h"
#include "../src/universal/com_math.h"
#include "../src/universal/assertive.h"
#include "../src/qcommon/qfiles.h"

extern int numthreads;

// counters are only bumped when running single threaded,
// because they are an awefull coherence problem
int	c_active_windings;
int	c_peak_windings;
int	c_winding_allocs;
int	c_winding_points;

#define	BOGUS_RANGE	WORLD_SIZE

void pw(winding_t *w)
{
	int		i;
	for (i=0 ; i<w->numpoints ; i++)
		printf ("(%5.1f, %5.1f, %5.1f)\n",w->p[i][0], w->p[i][1],w->p[i][2]);
}

int	c_removed;

typedef struct {
	int numpoints;
	double p[4][3];
} double_winding_t;

/*
=============
AllocWinding
=============
*/
winding_t	*AllocWinding (int points)
{
	winding_t	*w;
	int			s;

	if (numthreads == 1)
	{
		c_winding_allocs++;
		c_winding_points += points;
		c_active_windings++;
		if (c_active_windings > c_peak_windings)
			c_peak_windings = c_active_windings;
	}
	s = sizeof(vec_t)*3*points + sizeof(int);
	w = malloc (s);
	memset (w, 0, s);
	return w;
}

/*
==================
AllocDoubleWinding
==================
*/
void *AllocDoubleWinding (int points)
{
	void	*w;
	int		s;

	if (numthreads == 1)
	{
		c_winding_allocs++;
		c_winding_points += points;
		c_active_windings++;
		if (c_active_windings > c_peak_windings)
			c_peak_windings = c_active_windings;
	}
	s = sizeof(double)*3*points + sizeof(double);
	w = malloc (s);
	memset (w, 0, s);
	return w;
}

void FreeWinding (winding_t *w)
{
	if (*(unsigned *)w == 0xdeaddead)
		Error ("FreeWinding: freed a freed winding");
	*(unsigned *)w = 0xdeaddead;

	if (numthreads == 1)
		c_active_windings--;
	free (w);
}

/*
=============
FreeDoubleWinding
=============
*/
void FreeDoubleWinding(double_winding_t *w)
{
	if (w->numpoints == 0xdeaddead)
		Error("FreeWinding: freed a freed winding");
	w->numpoints = 0xdeaddead;
	if (numthreads == 1)
		c_active_windings--;
	free(w);
}

/*
============
RemoveColinearPoints
============
*/
void	RemoveColinearPoints (winding_t *w)
{
	int		i, j, k;
	vec3_t	v1, v2;
	int		nump;
	vec3_t	p[MAX_POINTS_ON_WINDING];

	nump = 0;
	for (i=0 ; i<w->numpoints ; i++)
	{
		j = (i+1)%w->numpoints;
		k = (i+w->numpoints-1)%w->numpoints;
		Vec3Sub (w->p[j], w->p[i], v1);
		Vec3Sub (w->p[i], w->p[k], v2);
		Vec3Normalize(v1);
		Vec3Normalize(v2);
		if (Vec3Dot(v1, v2) < 0.999)
		{
			Vec3Copy (w->p[i], p[nump]);
			nump++;
		}
	}

	if (nump == w->numpoints)
		return;

	if (numthreads == 1)
		c_removed += w->numpoints - nump;
	w->numpoints = nump;
	memcpy (w->p, p, nump*sizeof(p[0]));
}

/*
============
WindingPlane
============
*/
void WindingPlane (winding_t *w, vec3_t normal, vec_t *dist)
{
	vec3_t	v1, v2;

	Vec3Sub (w->p[1], w->p[0], v1);
	Vec3Sub (w->p[2], w->p[0], v2);
	Vec3Cross (v2, v1, normal);
	Vec3Normalize (normal);
	*dist = Vec3Dot (w->p[0], normal);
}

/*
=============
PlaneFromPointList
=============
*/
qboolean PlaneFromPointList( int pointCount, const vec3_t *points, vec3_t normal, vec_t *dist )
{
	int		i;
	vec3_t	v1, v2, cross;

	Vec3Clear( normal );
	for ( i = 2; i < pointCount; i++ )
	{
		Vec3Sub( points[i - 1], points[0], v1 );
		Vec3Sub( points[i], points[0], v2 );
		Vec3Cross( v2, v1, cross );
		Vec3Add( cross, normal, normal );
	}
	if ( Vec3Normalize( normal ) == 0 )
		return qfalse;
	*dist = Vec3Dot( points[0], normal );
	return qtrue;
}

/*
=============
WindingArea
=============
*/
vec_t	WindingArea (winding_t *w)
{
	int		i;
	vec3_t	d1, d2, cross;
	vec_t	total;

	total = 0;
	for (i=2 ; i<w->numpoints ; i++)
	{
		Vec3Sub (w->p[i-1], w->p[0], d1);
		Vec3Sub (w->p[i], w->p[0], d2);
		Vec3Cross (d1, d2, cross);
		total += 0.5f * Vec3Length( cross );
	}
	return total;
}

/*
=============
WindingAreaWithKnownNormal
=============
*/
vec_t	WindingAreaWithKnownNormal (const winding_t *w, const vec3_t normal)
{
	int		i;
	vec3_t	d1, d2, cross;
	vec_t	total;

	total = 0;
	for (i=2 ; i<w->numpoints ; i++)
	{
		Vec3Sub (w->p[i-1], w->p[0], d1);
		Vec3Sub (w->p[i], w->p[0], d2);
		Vec3Cross (d2, d1, cross);
		total += Vec3Dot( cross, normal );
	}
	return total * 0.5f;
}

#line 233
/*
=============
WindingBounds
=============
*/
void	WindingBounds (winding_t *w, vec3_t mins, vec3_t maxs)
{
	int		i,j;
	vec_t	*p;
	assert( w );
	assert( w->numpoints > 0 );

	Vec3Copy( w->p[0], mins );
	Vec3Copy( w->p[0], maxs );
	for (i=1 ; i<w->numpoints ; i++)
	{
		p = w->p[i];
		for (j=0 ; j<3 ; j++)
		{
			if (mins[j] > p[j])
				mins[j] = p[j];
			else if (maxs[j] < p[j])
				maxs[j] = p[j];
		}
	}
}

/*
=============
WindingCenter
=============
*/
void	WindingCenter (winding_t *w, vec3_t center)
{
	int		i;
	float	scale;

	Vec3Copy (vec3_origin, center);
	for (i=0 ; i<w->numpoints ; i++)
		Vec3Add (w->p[i], center, center);

	scale = 1.0f/w->numpoints;
	Vec3Scale (center, scale, center);
}

/*
=================
BaseWindingForPlane
=================
*/
winding_t *BaseWindingForPlane (vec3_t normal, vec_t dist)
{
	int		i, x;
	vec_t	max, v;
	vec3_t	org, vright, vup;
	winding_t	*w;

// find the major axis

	max = -BOGUS_RANGE;
	x = -1;
	for (i=0 ; i<3; i++)
	{
		v = fabs(normal[i]);
		if (v > max)
		{
			x = i;
			max = v;
		}
	}
	if (x==-1)
		Error ("BaseWindingForPlane: no axis found");

	Vec3Copy (vec3_origin, vup);
	switch (x)
	{
	case 0:
	case 1:
		vup[2] = 1;
		break;
	case 2:
		vup[0] = 1;
		break;
	}

	v = Vec3Dot (vup, normal);
	Vec3Mad (vup, -v, normal, vup);
#line 322
	Vec3Normalize (vup);

	Vec3Scale (normal, dist, org);

	Vec3Cross (vup, normal, vright);

	Vec3Scale (vup, MAX_WORLD_COORD, vup);
	Vec3Scale (vright, MAX_WORLD_COORD, vright);

// project a really big	axis aligned box onto the plane
	w = AllocWinding (4);

	Vec3Sub (org, vright, w->p[0]);
	Vec3Add (w->p[0], vup, w->p[0]);

	Vec3Add (org, vright, w->p[1]);
	Vec3Add (w->p[1], vup, w->p[1]);

	Vec3Add (org, vright, w->p[2]);
	Vec3Sub (w->p[2], vup, w->p[2]);

	Vec3Sub (org, vright, w->p[3]);
	Vec3Sub (w->p[3], vup, w->p[3]);

	w->numpoints = 4;

	return w;
}

#line 443
/*
==================
CopyWinding
==================
*/
winding_t	*CopyWinding (winding_t *w)
{
	int			size;
	winding_t	*c;

	c = AllocWinding (w->numpoints);
	size = (int)((winding_t *)0)->p[w->numpoints];
	memcpy (c, w, size);
	return c;
}

#line 459
/*
==================
ReverseWinding
==================
*/
winding_t	*ReverseWinding (winding_t *w)
{
	int			i;
	winding_t	*c;

	c = AllocWinding (w->numpoints);
	for (i=0 ; i<w->numpoints ; i++)
	{
		Vec3Copy (w->p[w->numpoints-1-i], c->p[i]);
	}
	c->numpoints = w->numpoints;
	return c;
}

#line 351
/*
=============
BaseWindingForPlaneDouble
=============
*/
double_winding_t *BaseWindingForPlaneDouble(vec3_t normal, vec_t dist)
{
	int i, x;
	vec_t max, v;
	vec3_t org, vright, vup;
	double_winding_t *w;

	max = -BOGUS_RANGE;
	x = -1;
	for (i = 0; i < 3; i++) {
		v = fabs(normal[i]);
		if (v > max) {
			x = i;
			max = v;
		}
	}
	if (x == -1)
		Error("BaseWindingForPlane: no axis found");

	Vec3Copy(vec3_origin, vup);
	switch (x) {
	case 0:
	case 1:
		vup[2] = 1;
		break;
	case 2:
		vup[0] = 1;
		break;
	}

	v = Vec3Dot(vup, normal);
	Vec3Mad(vup, -v, normal, vup);
#line 390
	Vec3Normalize(vup);
	Vec3Scale(normal, dist, org);
	Vec3Cross(vup, normal, vright);
	Vec3Scale(vup, MAX_WORLD_COORD, vup);
	Vec3Scale(vright, MAX_WORLD_COORD, vright);

	w = AllocDoubleWinding(4);
	w->p[0][0] = org[0] - vright[0] + vup[0];
	w->p[0][1] = org[1] - vright[1] + vup[1];
	w->p[0][2] = org[2] - vright[2] + vup[2];
	w->p[1][0] = org[0] + vright[0] + vup[0];
	w->p[1][1] = org[1] + vright[1] + vup[1];
	w->p[1][2] = org[2] + vright[2] + vup[2];
	w->p[2][0] = org[0] + vright[0] - vup[0];
	w->p[2][1] = org[1] + vright[1] - vup[1];
	w->p[2][2] = org[2] + vright[2] - vup[2];
	w->p[3][0] = org[0] - vright[0] - vup[0];
	w->p[3][1] = org[1] - vright[1] - vup[1];
	w->p[3][2] = org[2] - vright[2] - vup[2];
	w->numpoints = 4;
	return w;
}

/*
=============
WindingFromDouble
=============
*/
winding_t *WindingFromDouble(const double_winding_t *in)
{
	winding_t *out;
	int i, num;

	out = AllocWinding(in->numpoints);
	num = 0;
	for (i = 0; i < in->numpoints; i++) {
		out->p[num][0] = in->p[i][0];
		out->p[num][1] = in->p[i][1];
		out->p[num][2] = in->p[i][2];
		if (num && Vec3CompareEpsilon(out->p[num], out->p[num - 1]))
			continue;
		num++;
	}
	while (num > 0 && Vec3CompareEpsilon(out->p[num - 1], out->p[0]))
		num--;
	if (num < 3) {
		FreeWinding(out);
		return NULL;
	}
	out->numpoints = num;
	return out;
}

/*
=============
ClipWindingEpsilon
=============
*/
#line 499
void	ClipWindingEpsilon (winding_t *in, vec3_t normal, vec_t dist,
				vec_t epsilon, winding_t **front, winding_t **back, qboolean keepOn)
{
	double	dists[MAX_POINTS_ON_WINDING+4];
	int		sides[MAX_POINTS_ON_WINDING+4];
	int		counts[SIDE_CROSS + 1];
	double	dot;
	int		i, j;
	vec_t	*p1, *p2;
	vec3_t	mid;
	winding_t	*f, *b;
	int		maxPts;
	qboolean	exactAxialPlane;
	int		axialPlaneAxis;
	vec_t	axialPlaneDist;

	assert( in );
	assert( normal );
	assert( Vec3LengthSq( normal ) > 0 );
	assert( front );
	assert( back );

	counts[SIDE_ON] = counts[SIDE_BACK] = counts[SIDE_FRONT] = 0;

// determine sides for each point
	for (i=0 ; i<in->numpoints ; i++)
	{
		dot = DotProduct (in->p[i], normal);
		dot -= dist;
		dists[i] = dot;
		if (dot > epsilon)
			sides[i] = SIDE_FRONT;
		else if (dot < -epsilon)
			sides[i] = SIDE_BACK;
		else
			sides[i] = SIDE_ON;
		counts[sides[i]]++;
	}
	sides[i] = sides[0];
	dists[i] = dists[0];

	*back = *front = NULL;

	if (!counts[SIDE_FRONT])
	{
		*back = CopyWinding (in);
		if (keepOn && !counts[SIDE_BACK])
			*front = CopyWinding (in);
		return;
	}
	if (!counts[SIDE_BACK])
	{
		*front = CopyWinding (in);
		return;
	}

	// avoid round off error when possible
	exactAxialPlane = qtrue;
	axialPlaneAxis = -1;
	axialPlaneDist = 0;
	for (j=0 ; j<3 ; j++)
	{
		if (normal[j] == 1)
		{
			axialPlaneAxis = j;
			axialPlaneDist = dist;
		}
		else if (normal[j] == -1)
		{
			axialPlaneAxis = j;
			axialPlaneDist = -dist;
		}
		else if (normal[j] != 0)
		{
			exactAxialPlane = qfalse;
			break;
		}
	}
#line 581
	assertWithInt( !exactAxialPlane || (axialPlaneAxis >= 0 && axialPlaneAxis < 3), axialPlaneAxis );

	maxPts = in->numpoints+4;	// cant use counts[0]+2 because of fp grouping errors
	f = AllocWinding (maxPts);
	b = AllocWinding (maxPts);

	for (i=0 ; i<in->numpoints ; i++)
	{
		p1 = in->p[i];

		if (sides[i] == SIDE_ON)
		{
			Vec3Copy (p1, f->p[f->numpoints]);
			f->numpoints++;
			Vec3Copy (p1, b->p[b->numpoints]);
			b->numpoints++;
			continue;
		}

		if (sides[i] == SIDE_FRONT)
		{
			Vec3Copy (p1, f->p[f->numpoints]);
			f->numpoints++;
		}
		if (sides[i] == SIDE_BACK)
		{
			Vec3Copy (p1, b->p[b->numpoints]);
			b->numpoints++;
		}

		if (sides[i+1] == SIDE_ON || sides[i+1] == sides[i])
			continue;

	// generate a split point
		p2 = in->p[(i+1)%in->numpoints];

		for (j=0 ; j<3 ; j++)
			mid[j] = (p2[j]*dists[i] - p1[j]*dists[i+1]) / (dists[i] - dists[i+1]);
		if (exactAxialPlane)
			mid[axialPlaneAxis] = axialPlaneDist;

		Vec3Copy (mid, f->p[f->numpoints]);
		f->numpoints++;
		Vec3Copy (mid, b->p[b->numpoints]);
		b->numpoints++;
	}

#line 629
	assertMsg( f->numpoints <= maxPts, va( "%i > %i", f->numpoints, maxPts ) );
	assertMsg( b->numpoints <= maxPts, va( "%i > %i", b->numpoints, maxPts ) );
	assertWithInt( f->numpoints <= MAX_POINTS_ON_WINDING, f->numpoints );
	assertWithInt( b->numpoints <= MAX_POINTS_ON_WINDING, b->numpoints );

	*front = f;
	*back = b;
}

/*
=============
ChopWindingInPlace
=============
*/
void ChopWindingInPlace (winding_t **inout, vec3_t normal, vec_t dist, vec_t epsilon)
{
	winding_t	*in;
	vec_t	dists[MAX_POINTS_ON_WINDING+4];
	int		sides[MAX_POINTS_ON_WINDING+4];
	int		counts[3];
	vec_t	dot;
	int		i, j;
	vec_t	*p1, *p2;
	vec3_t	mid;
	winding_t	*f;
	int		maxpts;

	in = *inout;
	counts[0] = counts[1] = counts[2] = 0;

// determine sides for each point
	for (i=0 ; i<in->numpoints ; i++)
	{
		dot = Vec3Dot (in->p[i], normal);
		dot -= dist;
		dists[i] = dot;
		if (dot > epsilon)
			sides[i] = SIDE_FRONT;
		else if (dot < -epsilon)
			sides[i] = SIDE_BACK;
		else
		{
			sides[i] = SIDE_ON;
		}
		counts[sides[i]]++;
	}
	sides[i] = sides[0];
	dists[i] = dists[0];

	if (!counts[0])
	{
		FreeWinding (in);
		*inout = NULL;
		return;
	}
	if (!counts[1])
		return;		// inout stays the same

	maxpts = in->numpoints+4;	// cant use counts[0]+2 because
								// of fp grouping errors

	f = AllocWinding (maxpts);

	for (i=0 ; i<in->numpoints ; i++)
	{
		p1 = in->p[i];

		if (sides[i] == SIDE_ON)
		{
			Vec3Copy (p1, f->p[f->numpoints]);
			f->numpoints++;
			continue;
		}

		if (sides[i] == SIDE_FRONT)
		{
			Vec3Copy (p1, f->p[f->numpoints]);
			f->numpoints++;
		}

		if (sides[i+1] == SIDE_ON || sides[i+1] == sides[i])
			continue;

	// generate a split point
		p2 = in->p[(i+1)%in->numpoints];

		for (j=0 ; j<3 ; j++)
		{	// avoid round off error when possible
			if (normal[j] == 1)
				mid[j] = dist;
			else if (normal[j] == -1)
				mid[j] = -dist;
			else
				mid[j] = (p2[j]*dists[i] - p1[j]*dists[i+1]) / (dists[i]-dists[i+1]);
		}

		Vec3Copy (mid, f->p[f->numpoints]);
		f->numpoints++;
	}

	if (f->numpoints > maxpts)
		Error ("ClipWinding: points exceeded estimate");
	if (f->numpoints > MAX_POINTS_ON_WINDING)
		Error ("ClipWinding: MAX_POINTS_ON_WINDING");

	FreeWinding (in);
	*inout = f;
}

/*
=============
ChopWindingInPlaceDouble
=============
*/
void ChopWindingInPlaceDouble(double_winding_t **inout, vec3_t normal, vec_t dist, vec_t epsilon)
{
	double_winding_t	*in;
	double	dists[MAX_POINTS_ON_WINDING+4];
	int		sides[MAX_POINTS_ON_WINDING+4];
	int		counts[3];
	double	dot;
	int		i, j;
	double	*p1, *p2;
	double	mid[3];
	double_winding_t	*f;
	int		maxpts;

	in = *inout;
	counts[0] = counts[1] = counts[2] = 0;

	for (i=0 ; i<in->numpoints ; i++)
	{
		dot = in->p[i][0] * normal[0] + in->p[i][1] * normal[1] + in->p[i][2] * normal[2];
		dot -= dist;
		dists[i] = dot;
		if (dot > epsilon)
			sides[i] = SIDE_FRONT;
		else if (dot < -epsilon)
			sides[i] = SIDE_BACK;
		else
			sides[i] = SIDE_ON;
		counts[sides[i]]++;
	}
	sides[i] = sides[0];
	dists[i] = dists[0];

	if (!counts[0])
	{
		FreeDoubleWinding(in);
		*inout = NULL;
		return;
	}
	if (!counts[1])
		return;

	maxpts = in->numpoints + 4;
	f = AllocDoubleWinding(maxpts);

	for (i=0 ; i<in->numpoints ; i++)
	{
		p1 = in->p[i];

		if (sides[i] == SIDE_ON)
		{
			f->p[f->numpoints][0] = p1[0];
			f->p[f->numpoints][1] = p1[1];
			f->p[f->numpoints][2] = p1[2];
			f->numpoints++;
			continue;
		}

		if (sides[i] == SIDE_FRONT)
		{
			f->p[f->numpoints][0] = p1[0];
			f->p[f->numpoints][1] = p1[1];
			f->p[f->numpoints][2] = p1[2];
			f->numpoints++;
		}

		if (sides[i+1] == SIDE_ON || sides[i+1] == sides[i])
			continue;

		p2 = in->p[(i+1)%in->numpoints];

		for (j=0 ; j<3 ; j++)
		{
			if (normal[j] == 1)
				mid[j] = dist;
			else if (normal[j] == -1)
				mid[j] = -dist;
			else
				mid[j] = (p2[j]*dists[i] - p1[j]*dists[i+1]) / (dists[i]-dists[i+1]);
		}

		f->p[f->numpoints][0] = mid[0];
		f->p[f->numpoints][1] = mid[1];
		f->p[f->numpoints][2] = mid[2];
		f->numpoints++;
	}

	if (f->numpoints > maxpts)
		Error("ClipWinding: points exceeded estimate");
	if (f->numpoints > MAX_POINTS_ON_WINDING)
		Error("ClipWinding: MAX_POINTS_ON_WINDING");

	FreeDoubleWinding(in);
	*inout = f;
}

/*
=================
ChopWinding

Returns the fragment of in that is on the front side
of the cliping plane.  The original is freed.
=================
*/
winding_t	*ChopWinding (winding_t *in, vec3_t normal, vec_t dist)
{
	winding_t	*f, *b;

	ClipWindingEpsilon (in, normal, dist, ON_EPSILON, &f, &b, qfalse);
	FreeWinding (in);
	if (b)
		FreeWinding (b);
	return f;
}

/*
=================
CheckWinding

=================
*/
void CheckWinding (winding_t *w)
{
	int		i, j;
	vec_t	*p1, *p2;
	vec_t	d, edgedist;
	vec3_t	dir, edgenormal, facenormal;
	vec_t	area;
	vec_t	facedist;

	if (w->numpoints < 3)
		Error ("CheckWinding: %i points",w->numpoints);

	area = WindingArea(w);
	if (area < 1)
		Error ("CheckWinding: %f area", area);

	WindingPlane (w, facenormal, &facedist);

	for (i=0 ; i<w->numpoints ; i++)
	{
		p1 = w->p[i];

		for (j=0 ; j<3 ; j++)
			if (p1[j] > MAX_WORLD_COORD || p1[j] < MIN_WORLD_COORD)
				Error ("CheckFace: BUGUS_RANGE: %f",p1[j]);

		j = i+1 == w->numpoints ? 0 : i+1;

	// check the point is on the face plane
		d = Vec3Dot (p1, facenormal) - facedist;
		if (d < -ON_EPSILON || d > ON_EPSILON)
			Error ("CheckWinding: point off plane");

	// check the edge isnt degenerate
		p2 = w->p[j];
		Vec3Sub (p2, p1, dir);

		if (Vec3Length(dir) < ON_EPSILON)
			Error ("CheckWinding: degenerate edge");

		Vec3Cross (facenormal, dir, edgenormal);
		Vec3Normalize (edgenormal);
		edgedist = Vec3Dot (p1, edgenormal);
		edgedist += ON_EPSILON;

	// all other points must be on front side
		for (j=0 ; j<w->numpoints ; j++)
		{
			if (j == i)
				continue;
			d = Vec3Dot (w->p[j], edgenormal);
			if (d > edgedist)
				Error ("CheckWinding: non-convex");
		}
	}
}

/*
============
WindingDistanceBounds
============
*/
void WindingDistanceBounds( winding_t *w, const vec3_t normal, vec_t dist, vec_t *minDist, vec_t *maxDist )
{
	int		i;
	vec_t	d;

	*minDist = FLT_MAX;
	*maxDist = -FLT_MAX;
	for ( i = 0; i < w->numpoints; i++ )
	{
		d = Vec3Dot( w->p[i], normal ) - dist;
		if ( *minDist > d )
			*minDist = d;
		if ( *maxDist < d )
			*maxDist = d;
	}
}

/*
============
WindingOnPlaneSide
============
*/
int		WindingOnPlaneSide (winding_t *w, vec3_t normal, vec_t dist)
{
	qboolean	front, back;
	int			i;
	vec_t		d;

	front = qfalse;
	back = qfalse;
	for (i=0 ; i<w->numpoints ; i++)
	{
		d = Vec3Dot (w->p[i], normal) - dist;
		if (d < -ON_EPSILON)
		{
			if (front)
				return SIDE_CROSS;
			back = qtrue;
			continue;
		}
		if (d > ON_EPSILON)
		{
			if (back)
				return SIDE_CROSS;
			front = qtrue;
			continue;
		}
	}

	if (back)
		return SIDE_BACK;
	if (front)
		return SIDE_FRONT;
	return SIDE_ON;
}

/*
============
WindingIsOnPlane
============
*/
qboolean WindingIsOnPlane( winding_t *w, const vec3_t normal, vec_t dist, vec_t epsilon )
{
	int		i;
	vec_t	d;

	epsilon *= epsilon;
	for ( i = 0; i < w->numpoints; i++ )
	{
		d = Vec3Dot( w->p[i], normal ) - dist;
		if ( d * d > epsilon )
			return qfalse;
	}
	return qtrue;
}

/*
============
SnapWindingToPlane
============
*/
void SnapWindingToPlane( winding_t *w, const vec3_t normal, vec_t dist )
{
	int		i;
	vec_t	d;

	assert( w );
	assert( normal );

	for ( i = 0; i < w->numpoints; i++ )
	{
		d = Vec3Dot( w->p[i], normal ) - dist;
		Vec3Mad( w->p[i], -d, normal, w->p[i] );
		w->p[i][0] = FudgeFloat( w->p[i][0], 8, 12 );
		w->p[i][1] = FudgeFloat( w->p[i][1], 8, 12 );
		w->p[i][2] = FudgeFloat( w->p[i][2], 8, 12 );
	}
}

/*
=================
AddWindingToConvexHull

Both w and *hull are on the same plane
=================
*/
#define	MAX_HULL_POINTS		128

void	AddWindingToConvexHull( winding_t *w, winding_t **hull, vec3_t normal ) {
	int			i, j, k;
	float		*p, *copy;
	vec3_t		dir;
	float		d;
	int			numHullPoints, numNew;
	vec3_t		hullPoints[MAX_HULL_POINTS];
	vec3_t		newHullPoints[MAX_HULL_POINTS];
	vec3_t		hullDirs[MAX_HULL_POINTS];
	qboolean	hullSide[MAX_HULL_POINTS];
	qboolean	outside;

	if ( !*hull ) {
		*hull = CopyWinding( w );
		return;
	}

	numHullPoints = (*hull)->numpoints;
	memcpy( hullPoints, (*hull)->p, numHullPoints * sizeof(vec3_t) );

	for ( i = 0 ; i < w->numpoints ; i++ ) {
		p = w->p[i];

		// calculate hull side vectors
		for ( j = 0 ; j < numHullPoints ; j++ ) {
			k = ( j + 1 ) % numHullPoints;

			Vec3Sub( hullPoints[k], hullPoints[j], dir );
			Vec3Normalize( dir );
			Vec3Cross( normal, dir, hullDirs[j] );
		}

		outside = qfalse;
		for ( j = 0 ; j < numHullPoints ; j++ ) {
			Vec3Sub( p, hullPoints[j], dir );
			d = Vec3Dot( dir, hullDirs[j] );
			if ( d >= ON_EPSILON ) {
				outside = qtrue;
			}
			if ( d >= -ON_EPSILON ) {
				hullSide[j] = qtrue;
			} else {
				hullSide[j] = qfalse;
			}
		}

		// if the point is effectively inside, do nothing
		if ( !outside ) {
			continue;
		}

		// find the back side to front side transition
		for ( j = 0 ; j < numHullPoints ; j++ ) {
			if ( !hullSide[ j % numHullPoints ] && hullSide[ (j + 1) % numHullPoints ] ) {
				break;
			}
		}
		if ( j == numHullPoints ) {
			continue;
		}

		// insert the point here
		Vec3Copy( p, newHullPoints[0] );
		numNew = 1;

		// copy over all points that aren't double fronts
		j = (j+1)%numHullPoints;
		for ( k = 0 ; k < numHullPoints ; k++ ) {
			if ( hullSide[ (j+k) % numHullPoints ] && hullSide[ (j+k+1) % numHullPoints ] ) {
				continue;
			}
			copy = hullPoints[ (j+k+1) % numHullPoints ];
			Vec3Copy( copy, newHullPoints[numNew] );
			numNew++;
		}

		numHullPoints = numNew;
		memcpy( hullPoints, newHullPoints, numHullPoints * sizeof(vec3_t) );
	}

	FreeWinding( *hull );
	*hull = AllocWinding( numHullPoints );
	(*hull)->numpoints = numHullPoints;
	memcpy( (*hull)->p, hullPoints, numHullPoints * sizeof(vec3_t) );
}

// snapping windings to the integer grid

/*
=============
SnapWindingToPlaneDouble
=============
*/
void SnapWindingToPlaneDouble( double_winding_t *w, vec3_t normal, vec_t dist ) {
	int i, j;
	double point[3], rounded, oldDist, newDist, distance;
	for ( i = 0; i < w->numpoints; i++ ) {
		oldDist = normal[0] * w->p[i][0] + normal[1] * w->p[i][1] + normal[2] * w->p[i][2] - dist;
		for ( j = 0; j < 3; j++ ) {
			rounded = ftol( w->p[i][j] );
			if ( fabs( rounded - w->p[i][j] ) <= 10.0 * 0.001f )
				point[j] = rounded;
			else
				point[j] = w->p[i][j];
		}
		newDist = normal[0] * point[0] + normal[1] * point[1] + normal[2] * point[2] - dist;
		distance = oldDist;
		if ( fabs( newDist ) <= max( EQUAL_EPSILON, fabs( oldDist ) ) ) {
			distance = newDist;
			VectorCopy( point, w->p[i] );
		}
		if ( distance > EQUAL_EPSILON ) {
			w->p[i][0] -= normal[0] * distance;
			w->p[i][1] -= normal[1] * distance;
			w->p[i][2] -= normal[2] * distance;
		}
	}
}

#line 1166
/*
=============
CheckWindingPlane
=============
*/
void CheckWindingPlane( winding_t *w, vec3_t normal, vec_t dist ) {
	int		i;
	vec_t	error;

	if ( !w )
		return;

	for ( i = 0; i < w->numpoints; i++ ) {
		error = Vec3Dot( w->p[i], normal ) - dist;
		assertWithFloat( fabs( error ) < max( 0.1f, 0.00001f * fabs( dist ) ), error );
	}
}

/*
=============
ColinearEdge
=============
*/
int ColinearEdge( vec3_t pointA, vec3_t pointB, vec3_t lineEnd, vec_t tolerance ) {
	vec3_t delta, direction, projected;
	vec_t projection;
	float length;
	Vec3Sub( pointB, pointA, delta );
	Vec3Sub( lineEnd, pointA, direction );
	length = Vec3Normalize( direction );
	if ( length == 0 ) {
		return 0;
	}
	projection = Vec3Dot( direction, delta );
	Vec3Scale( direction, projection, projected );
	Vec3Sub( delta, projected, projected );
	if ( Vec3Length( projected ) < tolerance ) {
		return 1;
	}
	return 0;
}
/*
=============
ColinearEdge2D
=============
*/
int ColinearEdge2D( vec2_t pointA, vec2_t pointB, vec2_t lineEnd, vec_t tolerance ) {
	vec3_t delta, direction, projected;
	vec_t projection;
	float length;
	Vec2Sub( pointB, pointA, delta );
	Vec2Sub( lineEnd, pointA, direction );
	length = Vec2Normalize( direction );
	if ( length == 0 ) {
		return 0;
	}
	projection = Vec2Dot( direction, delta );
	Vec2Scale( direction, projection, projected );
	Vec2Sub( delta, projected, projected );
	if ( Vec2Length( projected ) < tolerance ) {
		return 1;
	}
	return 0;
}
/*
=============
PointsInFrontOfPlane
=============
*/
qboolean PointsInFrontOfPlane( vec3_t *points, int pointCount, const vec3_t normal, vec_t dist, vec_t epsilon ) {
	int i;
	vec_t d;
	for ( i = 0; i < pointCount; i++ ) {
		d = Vec3Dot( points[i], normal ) - dist;
		if ( d < -epsilon )
			return qfalse;
	}
	return qtrue;
}

/*
=============
PointsBehindPlane
=============
*/
qboolean PointsBehindPlane( vec3_t *points, int pointCount, const vec3_t normal, vec_t dist, vec_t epsilon ) {
	int i;

	for ( i = 0; i < pointCount; i++ ) {
		if ( Vec3Dot( points[i], normal ) - dist > epsilon )
			return qfalse;
	}
	return qtrue;
}

/*
=============
WindingEdgeSeparates

True if one of the edge planes of w puts all of other on its front side
=============
*/
qboolean WindingEdgeSeparates( winding_t *w, winding_t *other, const vec3_t normal, vec_t epsilon ) {
	int		i;
	vec3_t	edge;
	vec4_t	plane;

	for ( i = 0; i < w->numpoints; i++ ) {
		Vec3Sub( w->p[(i + 1) % w->numpoints], w->p[i], edge );
		Vec3Cross( normal, edge, plane );
		Vec3Normalize( plane );
		plane[3] = Vec3Dot( plane, w->p[i] );
		if ( PointsInFrontOfPlane( other->p, other->numpoints, plane, plane[3], epsilon ) )
			return qtrue;
	}
	return qfalse;
}

/*
=============
CoplanarWindingsDisjoint
=============
*/
qboolean CoplanarWindingsDisjoint( winding_t *a, winding_t *b, const vec3_t normal, vec_t epsilon ) {
	return WindingEdgeSeparates( a, b, normal, epsilon ) || WindingEdgeSeparates( b, a, normal, epsilon );
}

/*
=============
WindingContainsWinding

True if every point of inner is behind all edge planes of outer
=============
*/
qboolean WindingContainsWinding( winding_t *outer, winding_t *inner, const vec3_t normal, vec_t epsilon ) {
	int		i;
	vec3_t	edge;
	vec4_t	plane;

	for ( i = 0; i < outer->numpoints; i++ ) {
		Vec3Sub( outer->p[(i + 1) % outer->numpoints], outer->p[i], edge );
		Vec3Cross( normal, edge, plane );
		Vec3Normalize( plane );
		plane[3] = Vec3Dot( plane, outer->p[i] );
		if ( !PointsBehindPlane( inner->p, inner->numpoints, plane, plane[3], epsilon ) )
			return qfalse;
	}
	return qtrue;
}

/*
=============
WindingsAreEqual
=============
*/
qboolean WindingsAreEqual( winding_t *a, winding_t *b, const vec3_t normal, vec_t epsilon ) {
	return WindingContainsWinding( a, b, normal, epsilon ) && WindingContainsWinding( b, a, normal, epsilon );
}

/*
=============
WindingLargestTriangle
=============
*/
vec_t WindingLargestTriangle( winding_t *w, const vec3_t normal, int *index0, int *index1, int *index2 ) {
	int		i, j, k;
	vec3_t	edge0, edge1, cross;
	vec_t	area, bestArea;

	*index0 = 0;
	*index1 = 1;
	*index2 = 2;
	bestArea = 0;
	for ( k = 2; k < w->numpoints; k++ ) {
		for ( j = 1; j < k; j++ ) {
			Vec3Sub( w->p[k], w->p[j], edge1 );
			for ( i = 0; i < j; i++ ) {
				Vec3Sub( w->p[i], w->p[j], edge0 );
				Vec3Cross( edge0, edge1, cross );
				area = fabs( Vec3Dot( cross, normal ) );
				if ( area > bestArea ) {
					bestArea = area;
					*index0 = i;
					*index1 = j;
					*index2 = k;
				}
			}
		}
	}
	return bestArea;
}

#line 1363
/*
=============
WindingContainsAnyPoint

False if every point is outside one of the edges of w
=============
*/
qboolean WindingContainsAnyPoint( winding_t *w, const vec3_t normal, vec_t dist, vec3_t *points, int pointCount ) {
	byte	culled[16384];
	int		culledCount;
	int		i, j, k;
	vec3_t	edge;
	vec4_t	plane;

#line 1378
	assertWithInt( pointCount <= ARRAY_COUNT( culled ), pointCount );

	memset( culled, 0, pointCount );
	culledCount = 0;
	for ( j = w->numpoints - 1, i = 0; i < w->numpoints; j = i, i++ ) {
		Vec3Sub( w->p[i], w->p[j], edge );
		if ( Vec3LengthSq( edge ) < ON_EPSILON )
			continue;
		Vec3Cross( normal, edge, plane );
		Vec3Normalize( plane );
		plane[3] = Vec3Dot( plane, w->p[i] );
		for ( k = 0; k < pointCount; k++ ) {
			if ( culled[k] )
				continue;
			if ( Vec3Dot( plane, points[k] ) > plane[3] + ON_EPSILON ) {
				culled[k] = qtrue;
				culledCount++;
				if ( culledCount == pointCount )
					return qfalse;
			}
		}
	}
	return qtrue;
}

#line 1409
/*
============
RemoveDuplicatePoints
============
*/
void RemoveDuplicatePoints( winding_t *w, vec_t epsilon ) {
	int		ptIndex, lastKeptPtIndex;
	vec_t	epsilonSq;

	assert( w );
	assert( w->numpoints >= 3 );

	epsilonSq = epsilon * epsilon;
	while ( w->numpoints && Vec3DistanceSq( w->p[0], w->p[w->numpoints - 1] ) <= epsilonSq )
		w->numpoints--;

#line 1427
	if ( w->numpoints < 3 ) {
		w->numpoints = 0;
		return;
	}

	lastKeptPtIndex = 0;
	for ( ptIndex = 1; ptIndex < w->numpoints; ptIndex++ ) {
		if ( Vec3DistanceSq( w->p[ptIndex], w->p[lastKeptPtIndex] ) > epsilonSq ) {
			lastKeptPtIndex++;
			Vec3Copy( w->p[ptIndex], w->p[lastKeptPtIndex] );
		}
	}

	sanityCheckMsg( w->numpoints >= lastKeptPtIndex + 1, va( "%i %i", w->numpoints, lastKeptPtIndex ) );
	w->numpoints = lastKeptPtIndex + 1;
}
