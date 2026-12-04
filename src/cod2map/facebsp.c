#include <limits.h>
#include <float.h>
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../src/universal/assertive.h"


int			c_faceLeafs;
extern float	blockSize;
extern int		sweepSplit;

#define	SIDE_INVALID	0x80000000

typedef struct {
	int		planenum;
	int		value;
	int		splits;
} splitChoice_t;

static const float	splitNormalEpsilon[3] = { 0.96592581f, 0.99144489f, 1.0f };
static const float	splitSideEpsilon[3] = { 0.01f, 0.02f, 0.1f };
static const float	splitDistSqEpsilon[3] = { 0.2f * 0.2f, 0.05f * 0.05f, 0.0f };
static const float	splitPlaneEpsilon[3] = { 1.0f, 0.2f, 0.0f };

static float	*axialMins = NULL;
static float	*axialMaxs = NULL;
static float	*axialCoplanar = NULL;


/*
================
AllocBspFace
================
*/
bspface_t	*AllocBspFace( void ) {
	bspface_t	*f;

	f = malloc(sizeof(*f));
	memset( f, 0, sizeof(*f) );

	return f;
}

/*
================
FreeBspFace
================
*/
void	FreeBspFace( bspface_t *f ) {
	if ( f->w ) {
		FreeWinding( f->w );
	}
	free( f );
}

/*
================
SplitValue
================
*/
static int SplitValue( int splits, int facing ) {
	return facing - 2 * splits;
}

static int CompareFloats( const void *a, const void *b );
#line 79
/*
================
FaceSide
================
*/
static int FaceSide( bspface_t *face, const vec3_t normal, float dist, int pass ) {
	float	minDist, maxDist;

	WindingDistanceBounds( face->w, normal, dist, &minDist, &maxDist );
	if ( ( minDist > -splitPlaneEpsilon[pass] && maxDist < splitPlaneEpsilon[pass] )
		|| ( ( minDist * minDist < splitDistSqEpsilon[pass] || maxDist * maxDist < splitDistSqEpsilon[pass] )
		&& Vec3Dot( mapplanes[face->planenum].normal, normal ) > splitNormalEpsilon[pass] ) ) {
		return SIDE_INVALID;
	}
	if ( minDist > -splitSideEpsilon[pass] ) {
		return SIDE_FRONT;
	}
	if ( maxDist < splitSideEpsilon[pass] ) {
		return SIDE_BACK;
	}
	if ( minDist > -splitPlaneEpsilon[pass] || maxDist < splitPlaneEpsilon[pass] ) {
		return SIDE_INVALID;
	}
	return SIDE_CROSS;
}

/*
================
IsValidSplitPlane
================
*/
static qboolean IsValidSplitPlane( const vec4_t plane, bspface_t *list, int pass ) {
	bspface_t	*face;

	for ( face = list ; face ; face = face->next ) {
		if ( FaceSide( face, plane, plane[3], pass ) == SIDE_INVALID ) {
			return qfalse;
		}
	}
	return qtrue;
}

#line 161
/*
================
SelectFaceSplit
================
*/
static void SelectFaceSplit( splitChoice_t *best, bspface_t *list, int pass ) {
	bspface_t	*split;
	bspface_t	*check;
	plane_t		*plane;
	int			splits, facing;
	int			value;

	for ( split = list ; split ; split = split->next ) {
		plane = &mapplanes[ split->planenum ];
		facing = 0;
		splits = 0;
		for ( check = list ; check ; check = check->next ) {
			if ( split->planenum == check->planenum ) {
				facing++;
				continue;
			}
			switch ( FaceSide( check, plane->normal, plane->dist, pass ) ) {
			case SIDE_FRONT:
				break;
			case SIDE_BACK:
				break;
			case SIDE_CROSS:
				splits++;
				break;
			case SIDE_INVALID:
				goto nextSplit;
			default:
				sanityCheckFail( "unhandled side" );
				break;
			}
		}
		value = SplitValue( splits, facing );
		if ( value > best->value || ( value == best->value && splits < best->splits ) ) {
			best->planenum = split->planenum;
			best->value = value;
			best->splits = splits;
		}
nextSplit:
		;
	}
}

#line 239
/*
================
SelectAxialSplit
================
*/
static void SelectAxialSplit( splitChoice_t *best, bspface_t *list, int faceCount, int pass ) {
	int			axis;
	int			i;
	bspface_t	*face;
	float		mins, maxs;
	int			axialMinMaxCount, axialCoplanarCount;
	int			minIndex, maxIndex, coplanarIndex;
	int			coplanarCount, frontCount, backCount, splitCount;
	int			startCount, coplanarHere;
	float		dist, nextDist;
	int			value;
	vec4_t		plane;
	vec4_t		bestPlane;
	qboolean	found;

	found = qfalse;
	for ( axis = 0 ; axis < 3 ; axis++ ) {
		float	*minList = axialMins;
		float	*maxList = axialMaxs;
		axialCoplanarCount = 0;
		axialMinMaxCount = 0;
		for ( face = list ; face ; face = face->next ) {
			mins = face->w->p[0][axis];
			maxs = face->w->p[0][axis];
			for ( i = 0 ; i < face->w->numpoints ; i++ ) {
				if ( mins > face->w->p[i][axis] ) {
					mins = face->w->p[i][axis];
				} else if ( maxs < face->w->p[i][axis] ) {
					maxs = face->w->p[i][axis];
				}
			}
			if ( maxs - mins < 0.001f ) {
				axialCoplanar[axialCoplanarCount] = ( mins + maxs ) * 0.5f;
				axialCoplanarCount++;
			} else {
				minList[axialMinMaxCount] = mins;
				maxList[axialMinMaxCount] = maxs;
				axialMinMaxCount++;
			}
		}
		assert( axialMinMaxCount <= faceCount );
		assert( axialCoplanarCount <= faceCount );
		assert( axialMinMaxCount + axialCoplanarCount == faceCount );

#line 301
		qsort( axialMins, axialMinMaxCount, sizeof( float ), CompareFloats );
		qsort( axialMaxs, axialMinMaxCount, sizeof( float ), CompareFloats );
		qsort( axialCoplanar, axialCoplanarCount, sizeof( float ), CompareFloats );

		coplanarCount = 0;
		frontCount = 0;
		backCount = faceCount;
		splitCount = 0;
		minIndex = 0;
		maxIndex = 0;
		coplanarIndex = 0;
		startCount = 0;
		coplanarHere = 0;
		if ( axialMins[0] < axialCoplanar[0] ) {
			nextDist = axialMins[0];
		} else {
			nextDist = axialCoplanar[0];
		}
		while ( nextDist < FLT_MAX ) {
			dist = nextDist;
			nextDist = FLT_MAX;

			splitCount += startCount;
			backCount -= startCount;
			startCount = 0;
			while ( minIndex < axialMinMaxCount && axialMins[minIndex] == dist ) {
				startCount++;
				minIndex++;
			}
			if ( minIndex < axialMinMaxCount && axialMins[minIndex] < nextDist ) {
				nextDist = axialMins[minIndex];
			}

			while ( maxIndex < axialMinMaxCount && axialMaxs[maxIndex] == dist ) {
				frontCount++;
				splitCount--;
				maxIndex++;
			}
			if ( maxIndex < axialMinMaxCount && axialMaxs[maxIndex] < nextDist ) {
				nextDist = axialMaxs[maxIndex];
			}

			frontCount += coplanarHere;
			coplanarCount -= coplanarHere;
			coplanarHere = 0;
			while ( coplanarIndex < axialCoplanarCount && axialCoplanar[coplanarIndex] == dist ) {
				coplanarHere++;
				coplanarIndex++;
			}
			coplanarCount += coplanarHere;
			backCount -= coplanarHere;
			if ( coplanarIndex < axialCoplanarCount && axialCoplanar[coplanarIndex] < nextDist ) {
				nextDist = axialCoplanar[coplanarIndex];
			}

			assert( coplanarCount + frontCount + backCount + splitCount == faceCount );
			assert( coplanarCount >= 0 );
			assert( frontCount >= 0 );
			assert( backCount >= 0 );
			assert( splitCount >= 0 );

			if ( frontCount && backCount && abs( frontCount - backCount ) >= faceCount / 2 ) {
				value = SplitValue( splitCount, coplanarCount );
				if ( value > best->value || ( value == best->value && splitCount < best->splits ) ) {
					Vec3Clear( plane );
					plane[axis] = 1.0f;
					plane[3] = dist;
					if ( IsValidSplitPlane( plane, list, pass ) ) {
						best->value = value;
						best->splits = splitCount;
						Vec4Copy( plane, bestPlane );
						found = qtrue;
					}
				}
			}
		}
	}

	if ( found ) {
		best->planenum = FindFloatPlane( bestPlane, bestPlane[3] );
	}
}

#line 64
/*
================
CompareFloats
================
*/
static int CompareFloats( const void *a, const void *b ) {
	float	delta;

	delta = *(const float *)a - *(const float *)b;
	if ( delta < 0 ) {
		return -1;
	}
	return delta > 0;
}

#line 388
/*
================
SelectSplitPlaneNumSweep
================
*/
static int SelectSplitPlaneNumSweep( node_t *node, bspface_t *list, int faceCount ) {
	splitChoice_t	best;
	qboolean		tryFaces;
	int				pass;

	if ( !faceCount ) {
		return -1;
	}
	if ( faceCount == 1 ) {
		return list->planenum;
	}

	best.planenum = -1;
	best.value = INT_MIN;
	best.splits = INT_MAX;
	tryFaces = qfalse;
	if ( faceCount <= 64 || ( node->maxs[0] - node->mins[0] < blockSize && node->maxs[1] - node->mins[1] < blockSize ) ) {
		tryFaces = qtrue;
	}
	for ( pass = 0 ; pass < 3 && best.planenum < 0 ; pass++ ) {
		if ( tryFaces ) {
			SelectFaceSplit( &best, list, pass );
		}
		SelectAxialSplit( &best, list, faceCount, pass );
		if ( best.planenum < 0 && !tryFaces ) {
			SelectFaceSplit( &best, list, pass );
		}
	}
	return best.planenum;
}

#line 430
/*
================
SelectSplitPlaneNum
================
*/
int SelectSplitPlaneNum( node_t *node, bspface_t *list, int pass ) {
	bspface_t	*split;
	bspface_t	*check;
	bspface_t	*bestSplit;
	int			splits, facing;
	plane_t		*plane;
	int			value, bestValue;
	int			i;
	vec3_t		normal;
	float		dist;
	int			planenum;

	// if it is crossing a block boundary, force a split
	if ( blockSize ) {
		for ( i = 0 ; i < 2 ; i++ ) {
			dist = blockSize * ( (float)floor( node->mins[i] / blockSize ) + 1.0f );
			if ( node->maxs[i] > dist ) {
				Vec3Clear( normal );
				normal[i] = 1;
				dist = ftol( ( node->maxs[i] + node->mins[i] ) / blockSize * 0.5f ) * blockSize;
				sanityCheck( dist > node->mins[i] );
				sanityCheck( dist < node->maxs[i] );
				planenum = FindFloatPlane( normal, dist );
				assert( (planenum & 1) == 0 );
				return planenum;
			}
		}
	}

	// pick one of the face planes
	bestValue = INT_MIN;
	bestSplit = list;

	for ( split = list ; split ; split = split->next ) {
		split->checked = qfalse;
	}

	for ( split = list ; split ; split = split->next ) {
		if ( split->checked ) {
			continue;
		}
		plane = &mapplanes[ split->planenum ];
		splits = 0;
		facing = 0;
		for ( check = list ; check ; check = check->next ) {
			if ( check->planenum == split->planenum ) {
				facing++;
				check->checked = qtrue;	// won't need to test this plane again
				continue;
			}
			switch ( FaceSide( check, plane->normal, plane->dist, pass ) ) {
			case SIDE_CROSS:
				splits++;
				break;
			case SIDE_INVALID:
				goto nextSplit;
			}
		}
		value = SplitValue( splits, facing );
		if ( plane->type < 3 ) {
			value += 5;		// axial is better
		}
		value += split->priority;		// prioritize hints higher

		if ( value > bestValue ) {
			bestValue = value;
			bestSplit = split;
		}
nextSplit:
		;
	}

	if ( !bestSplit ) {
		return -1;
	}

	return bestSplit->planenum;
}

/*
================
CountFaceList
================
*/
int	CountFaceList( bspface_t *list ) {
	int		c;
	c = 0;
	for ( ; list ; list = list->next ) {
		c++;
	}
	return c;
}

/*
================
BuildFaceTree_r
================
*/
void	BuildFaceTree_r( node_t *node, bspface_t *list, int faceCount ) {
	bspface_t	*split;
	bspface_t	*next;
	int			side;
	plane_t		*plane;
	bspface_t	*newFace;
	bspface_t	*childLists[2];
	int			childCounts[2];
	winding_t	*frontWinding, *backWinding;
	int			i;
	int			splitPlaneNum;

	if ( sweepSplit ) {
		splitPlaneNum = SelectSplitPlaneNumSweep( node, list, faceCount );
	} else {
		for ( i = 0 ; i < 3 ; i++ ) {
			splitPlaneNum = SelectSplitPlaneNum( node, list, i );
			if ( splitPlaneNum >= 0 ) {
				break;
			}
		}
	}

	// if we don't have any more faces, this is a node
	if ( splitPlaneNum == -1 ) {
		node->planenum = PLANENUM_LEAF;
		c_faceLeafs++;
		return;
	}

	// partition the list
	node->planenum = splitPlaneNum;
	plane = &mapplanes[ splitPlaneNum ];
	childLists[0] = NULL;
	childLists[1] = NULL;
	childCounts[0] = 0;
	childCounts[1] = 0;
	for ( split = list ; split ; split = next ) {
		next = split->next;

		if ( split->planenum == node->planenum ) {
			FreeBspFace( split );
			continue;
		}

		side = WindingOnPlaneSide( split->w, plane->normal, plane->dist );

		if ( side == SIDE_CROSS ) {
			ClipWindingEpsilon( split->w, plane->normal, plane->dist, CLIP_EPSILON * 2,
				&frontWinding, &backWinding , qfalse);
			if ( frontWinding ) {
				newFace = AllocBspFace();
				newFace->w = frontWinding;
				newFace->next = childLists[0];
				newFace->planenum = split->planenum;
				newFace->priority = split->priority;
				childLists[0] = newFace;
				childCounts[0]++;
			}
			if ( backWinding ) {
				newFace = AllocBspFace();
				newFace->w = backWinding;
				newFace->next = childLists[1];
				newFace->planenum = split->planenum;
				newFace->priority = split->priority;
				childLists[1] = newFace;
				childCounts[1]++;
			}
			FreeBspFace( split );
		} else if ( side == SIDE_FRONT ) {
			split->next = childLists[0];
			childLists[0] = split;
			childCounts[0]++;
		} else if ( side == SIDE_BACK ) {
			split->next = childLists[1];
			childLists[1] = split;
			childCounts[1]++;
		}
	}

	// recursively process children
	for ( i = 0 ; i < 2 ; i++ ) {
		node->children[i] = AllocNode();
		node->children[i]->parent = node;
		Vec3Copy( node->mins, node->children[i]->mins );
		Vec3Copy( node->maxs, node->children[i]->maxs );
	}

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( plane->normal[i] == 1 ) {
			node->children[0]->mins[i] = plane->dist;
			node->children[1]->maxs[i] = plane->dist;
			break;
		}
	}

	for ( i = 0 ; i < 2 ; i++ ) {
		BuildFaceTree_r ( node->children[i], childLists[i], childCounts[i] );
	}
}

/*
================
FaceBSP

List will be freed before returning
================
*/
tree_t *FaceBSP( bspface_t *list ) {
	tree_t		*tree;
	bspface_t	*face;
	int			i;
	int			count;

	qprintf( "--- FaceBSP---\n" );

	tree = AllocTree ();

	count = 0;
	for ( face = list ; face ; face = face->next ) {
		count++;
		for ( i = 0 ; i < face->w->numpoints ; i++ ) {
			AddPointToBounds( face->w->p[i], tree->mins, tree->maxs);
		}
	}
	qprintf( "%5i faces\n", count );

	tree->headnode = AllocNode();
	Vec3Copy( tree->mins, tree->headnode->mins );
	Vec3Copy( tree->maxs, tree->headnode->maxs );
	c_faceLeafs = 0;

	if ( sweepSplit ) {
		axialCoplanar = malloc( count * sizeof( float ) );
		axialMins = malloc( count * sizeof( float ) );
		axialMaxs = malloc( count * sizeof( float ) );
		BuildFaceTree_r ( tree->headnode, list, count );
		free( axialMaxs );
		free( axialMins );
		free( axialCoplanar );
	} else {
		BuildFaceTree_r ( tree->headnode, list, count );
	}

	qprintf( "%5i leafs\n", c_faceLeafs );

	return tree;
}

/*
=================
BspFaceForPortal
=================
*/
bspface_t *BspFaceForPortal( portal_t *p ) {
	bspface_t	*f;

	f = AllocBspFace();
	f->w = CopyWinding( p->winding );
	f->planenum = p->onnode->planenum & ~1;

	return f;
}

/*
=================
MakeStructuralBspFaceList
=================
*/
bspface_t	*MakeStructuralBspFaceList( bspbrush_t *list ) {
	bspbrush_t	*b;
	int			i;
	side_t		*s;
	winding_t	*w;
	bspface_t	*f, *flist;

	flist = NULL;
	for ( b = list ; b ; b = b->next ) {
		if ( b->detail ) {
			continue;
		}
		for ( i = 0 ; i < b->sideCount ; i++ ) {
			s = &b->sides[i];
			w = s->winding;
			if ( !w ) {
				continue;
			}
			f = AllocBspFace();
			f->w = CopyWinding( w );
			f->planenum = s->planenum & ~1;
			f->next = flist;
			flist = f;
		}
	}

	return flist;
}

/*
=================
MakeVisibleBspFaceList
=================
*/
bspface_t	*MakeVisibleBspFaceList( bspbrush_t *list ) {
	bspbrush_t	*b;
	int			i;
	side_t		*s;
	winding_t	*w;
	bspface_t	*f, *flist;

	flist = NULL;
	for ( b = list ; b ; b = b->next ) {
		if ( b->detail && !b->portal ) {
			continue;
		}
		for ( i = 0 ; i < b->sideCount ; i++ ) {
			s = &b->sides[i];
			w = s->visibleHull;
			if ( !w ) {
				continue;
			}
			if ( b->detail && !( s->shaderInfo->surfaceFlags & SURF_PORTAL ) ) {
				continue;
			}
			f = AllocBspFace();
			f->w = CopyWinding( w );
			f->planenum = s->planenum & ~1;
			f->next = flist;
			flist = f;
		}
	}

	return flist;
}
