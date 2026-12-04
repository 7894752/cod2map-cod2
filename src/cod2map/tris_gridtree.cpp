#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "tris.h"
#include "tris_auxdata.h"

#line 9
// Fixed-depth spatial tree storing triangle surfaces at the smallest node
// containing their bounds.

#line 13
#define	WINDING_TREE_LEAF_DEPTH		20u

struct GridTreeNode
{
	float				dist;
	triSurf_t			*surfs;
};


// The nodes form an implicit complete binary tree stored in one array: node 0 is the root and
// node n has its front child at 2n + 1 and its back child at 2n + 2, so a leaf index follows
// from the path of sides alone and no child pointers are stored.

#line 30
static inline int GridTreeChild( int nodeIndex, int side )
{
	assert( side == SIDE_FRONT || side == SIDE_BACK );
	return nodeIndex * 2 + 1 + side;
}

struct GridTreeGlobals
{
	GridTreeNode		*root;
};

static const int gridTreeAxis[WINDING_TREE_LEAF_DEPTH + 1] = { 0, 1, 0, 1, 0, 1, 2, 0, 1, 0, 1, 0, 1, 2, 0, 1, 0, 1, 0, 1, 2 };

static GridTreeGlobals gridTreeGlob;

static void BuildGridTree_r( int nodeIndex, const vec3_t mins, const vec3_t maxs, int depth )
{
	int		axis;
	float	dist;
	vec3_t	frontMins;
	vec3_t	backMaxs;

	axis = gridTreeAxis[depth];
	dist = ( mins[axis] + maxs[axis] ) * 0.5f;
	gridTreeGlob.root[nodeIndex].surfs = NULL;
	gridTreeGlob.root[nodeIndex].dist = dist;
	if ( depth == WINDING_TREE_LEAF_DEPTH )
		return;
	Vec3Copy( mins, frontMins );
	Vec3Copy( maxs, backMaxs );
	frontMins[axis] = gridTreeGlob.root[nodeIndex].dist;
	backMaxs[axis] = gridTreeGlob.root[nodeIndex].dist;
	BuildGridTree_r( GridTreeChild( nodeIndex, SIDE_BACK ), mins, backMaxs, depth + 1 );
	BuildGridTree_r( GridTreeChild( nodeIndex, SIDE_FRONT ), frontMins, maxs, depth + 1 );
}

#line 63
void BuildGridTree( const vec3_t mins, const vec3_t maxs )
{
	assert( gridTreeGlob.root );
	BuildGridTree_r( 0, mins, maxs, 0 );
}

#line 71
static int GridTreeBoundsSide( int nodeIndex, int depth, const vec3_t mins, const vec3_t maxs )
{
	int		axis;

	assert( depth >= 0 && depth < WINDING_TREE_LEAF_DEPTH );
	axis = gridTreeAxis[depth];
	if ( maxs[axis] <= gridTreeGlob.root[nodeIndex].dist )
		return SIDE_BACK;
	if ( mins[axis] >= gridTreeGlob.root[nodeIndex].dist )
		return SIDE_FRONT;
	return SIDE_CROSS;
}

#line 86
GridTreeNode *FindGridTreeNode( const vec3_t mins, const vec3_t maxs )
{
	int		nodeIndex;
	int		depth;
	int		side;

	assert( mins );
	assert( maxs );
	assert( gridTreeGlob.root );
	nodeIndex = 0;
	for ( depth = 0; depth < WINDING_TREE_LEAF_DEPTH; depth++ )
	{
		side = GridTreeBoundsSide( nodeIndex, depth, mins, maxs );
		if ( side == SIDE_CROSS )
			break;
		nodeIndex = GridTreeChild( nodeIndex, side );
	}
	return &gridTreeGlob.root[nodeIndex];
}

#line 108
void LinkTriSurfIntoGridTree( triSurf_t *surf )
{
	GridTreeNode	*node;

	node = FindGridTreeNode( surf->mins, surf->maxs );
	assert( node );
	surf->gridPrev = NULL;
	surf->gridNext = node->surfs;
	if ( surf->gridNext )
		surf->gridNext->gridPrev = surf;
	node->surfs = surf;
}

#line 124
void UnlinkTriSurfFromGridTree( triSurf_t *surf )
{
	GridTreeNode	*node;

	if ( gridTreeGlob.root )
	{
	if ( surf->gridNext )
			surf->gridNext->gridPrev = surf->gridPrev;
		if ( surf->gridPrev )
		{
			surf->gridPrev->gridNext = surf->gridNext;
		}
		else
		{
			node = FindGridTreeNode( surf->mins, surf->maxs );
			assert( node );
			if ( node->surfs == surf )
				node->surfs = surf->gridNext;
		}
		surf->gridPrev = NULL;
		surf->gridNext = NULL;
	}
}

static void ForEachTriSurfInBounds_r( const vec3_t mins, const vec3_t maxs, int nodeIndex, int depth, void (*callback)( triSurf_t *surf ) )
{
	GridTreeNode	*node;
	triSurf_t		*surf;
	triSurf_t		*next;
	int				axis;

	node = &gridTreeGlob.root[nodeIndex];
	for ( surf = node->surfs; surf; surf = next )
	{
		next = surf->gridNext;
		if ( BoundsOverlap( surf->mins, surf->maxs, mins, maxs ) )
			callback( surf );
	}
	if ( depth == WINDING_TREE_LEAF_DEPTH )
		return;
	axis = gridTreeAxis[depth];
	if ( mins[axis] <= node->dist )
		ForEachTriSurfInBounds_r( mins, maxs, GridTreeChild( nodeIndex, SIDE_BACK ), depth + 1, callback );
	if ( maxs[axis] >= node->dist )
		ForEachTriSurfInBounds_r( mins, maxs, GridTreeChild( nodeIndex, SIDE_FRONT ), depth + 1, callback );
}

void ForEachTriSurfInBounds( const vec3_t mins, const vec3_t maxs, void (*callback)( triSurf_t *surf ) )
{
	ForEachTriSurfInBounds_r( mins, maxs, 0, 0, callback );
}

static int CountTriSurfsInBounds_r( const vec3_t mins, const vec3_t maxs, int nodeIndex, int depth, int maxCount )
{
	GridTreeNode	*node;
	triSurf_t		*surf;
	int				count;
	int				axis;

	node = &gridTreeGlob.root[nodeIndex];
	count = 0;
	for ( surf = node->surfs; surf; surf = surf->gridNext )
	{
		if ( BoundsOverlap( surf->mins, surf->maxs, mins, maxs ) )
		{
			count++;
			if ( count > maxCount )
				return count;
		}
	}
	if ( depth == WINDING_TREE_LEAF_DEPTH )
		return count;
	axis = gridTreeAxis[depth];
	if ( mins[axis] <= node->dist )
	{
		count += CountTriSurfsInBounds_r( mins, maxs, GridTreeChild( nodeIndex, SIDE_BACK ), depth + 1, maxCount - count );
		if ( count > maxCount )
			return count;
	}
	if ( maxs[axis] >= node->dist )
		count += CountTriSurfsInBounds_r( mins, maxs, GridTreeChild( nodeIndex, SIDE_FRONT ), depth + 1, maxCount - count );
	return count;
}

int CountTriSurfsInBounds( const vec3_t mins, const vec3_t maxs, int maxCount )
{
	return CountTriSurfsInBounds_r( mins, maxs, 0, 0, maxCount );
}

#line 223
void AllocGridTree( void )
{
	assert( gridTreeGlob.root == NULL );
	gridTreeGlob.root = new GridTreeNode[( 2 << WINDING_TREE_LEAF_DEPTH ) - 1];
}


void FreeGridTree( void )
{
	assert( gridTreeGlob.root );
	delete[] gridTreeGlob.root;
	gridTreeGlob.root = NULL;
}
