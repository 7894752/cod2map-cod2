#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "tris.h"
#include "tris_auxdata.h"

#line 9
// Merge overlapping coplanar triangle surfaces within a visibility group.
// Surfaces are indexed in an axial BSP tree; intersecting pairs are split
// into the outside pieces and a shared piece with coalesced properties.

#line 16
#define	MAX_COINCIDENT_WINDINGS		8
#define	COINCIDENT_EPSILON			0.05f
#define	COALESCE_HASH_SIZE			256
#define	COALESCE_LEAF_SURFS			16

struct CoalesceSurfLink
{
	CoalesceSurfLink	*next;
	triSurf_t			*surf;
};

struct CoalesceNode
{
	int					axis;		// -1 for a leaf
	union
	{
		float				dist;
		CoalesceSurfLink	*surfs;
	};
	CoalesceNode		*children[2];
};

struct CoalesceGlobals
{
	triSurfProps_t		*propsHash[COALESCE_HASH_SIZE];
	CoalesceNode		*tree;
	triSurf_t			**listHead;
};

static CoalesceGlobals coalesceGlob;

int CoalesceBoundsSide( float mins, float maxs, float dist )
{
	if ( mins > dist )
		return SIDE_FRONT;
	if ( maxs < dist )
		return SIDE_BACK;
	return SIDE_CROSS;
}

static int ForEachCoalesceLeaf( CoalesceNode *node, const vec3_t mins, const vec3_t maxs, int (*callback)( CoalesceNode *leaf, triSurf_t *surf ), triSurf_t *surf )
{
	int		side;

	if ( node->axis == -1 )
		return callback( node, surf );
	side = CoalesceBoundsSide( mins[node->axis], maxs[node->axis], node->dist );
	if ( side != SIDE_CROSS )
		return ForEachCoalesceLeaf( node->children[side], mins, maxs, callback, surf );
	if ( ForEachCoalesceLeaf( node->children[SIDE_BACK], mins, maxs, callback, surf ) == 1 )
		return 1;
	return ForEachCoalesceLeaf( node->children[SIDE_FRONT], mins, maxs, callback, surf );
}

static int RemoveSurfFromCoalesceLeaf( CoalesceNode *leaf, triSurf_t *surf )
{
	CoalesceSurfLink	**link;
	CoalesceSurfLink	*removed;

	for ( link = &leaf->surfs; *link; )
	{
		if ( (*link)->surf == surf )
		{
			removed = *link;
			*link = removed->next;
			delete removed;
		}
		else
		{
			link = &(*link)->next;
		}
	}
	return 0;
}

static int AddSurfToCoalesceLeaf( CoalesceNode *leaf, triSurf_t *surf )
{
	CoalesceSurfLink	*link;

	link = new CoalesceSurfLink;
	link->surf = surf;
	link->next = leaf->surfs;
	leaf->surfs = link;
	return 0;
}

#line 130
static int CollectCoalesceProps( triSurfProps_t *props, triSurfProps_t **propsArray, int propsCount, winding_t *w )
{
	triPropsLink_t	*link;
	int				propsIndex;
	vec3_t			center;

	if ( props->coalesceChain )
	{
		for ( link = props->coalesceChain; link; link = link->next )
			propsCount = CollectCoalesceProps( link->props, propsArray, propsCount, w );
		return propsCount;
	}
	for ( propsIndex = 0; propsIndex < propsCount; propsIndex++ )
	{
		if ( TriSurfPropsMatch( propsArray[propsIndex], props, w ) )
			return propsCount;
	}
	if ( propsCount == MAX_COINCIDENT_WINDINGS )
	{
		WindingCenter( w, center );
		Error( "MAX_COINCIDENT_WINDINGS (%i) exceeded.  Too many polys overlap at %g %g %g.\n", MAX_COINCIDENT_WINDINGS, center[0], center[1], center[2] );
	}
	sanityCheck( propsIndex == propsCount );
	while ( propsIndex > 0 && propsArray[propsIndex - 1] > props )
	{
		propsArray[propsIndex] = propsArray[propsIndex - 1];
		propsIndex--;
	}
	propsArray[propsIndex] = props;
	return propsCount + 1;
}


static int CoalesceChainMatchesArray( const triPropsLink_t *coalesceChain, triSurfProps_t **coalesceArray, int coalesceCount )
{
	int		index;

	assert( coalesceChain );
	assert( coalesceArray );
	assert( coalesceCount >= 2 );
	for ( index = 0; index < coalesceCount; index++ )
	{
		if ( !coalesceChain || coalesceArray[index] != coalesceChain->props )
			return 0;
		coalesceChain = coalesceChain->next;
	}
	return coalesceChain == NULL;
}

static triPropsLink_t *BuildCoalesceChain( triSurfProps_t **coalesceArray, int coalesceCount )
{
	triPropsLink_t	*link;

	if ( !coalesceCount )
		return NULL;
	link = new triPropsLink_t;
	link->props = coalesceArray[0];
	link->next = BuildCoalesceChain( coalesceArray + 1, coalesceCount - 1 );
	return link;
}

static int HashCoalesceArray( triSurfProps_t **coalesceArray, int coalesceCount )
{
	const byte		*bytes;
	unsigned int	byteIndex;
	int				hash;

	bytes = (const byte *)coalesceArray;
	hash = 0;
	for ( byteIndex = 0; byteIndex < coalesceCount * sizeof( *coalesceArray ); byteIndex++ )
		hash = hash * ( byteIndex + 118 ) + bytes[byteIndex];
	return hash & ( COALESCE_HASH_SIZE - 1 );
}

#line 214
static triSurfProps_t *CoalesceSurfProps( triSurfProps_t *props0, triSurfProps_t *props1, winding_t *w )
{
	triSurfProps_t	*coalesceArray[MAX_COINCIDENT_WINDINGS];
	int				coalesceCount;
	int				hash;
	triSurfProps_t	*coalescedSurfProps;

	if ( TriSurfPropsMatch( props0, props1, w ) )
		return props0;
	coalesceCount = CollectCoalesceProps( props0, coalesceArray, 0, w );
	coalesceCount = CollectCoalesceProps( props1, coalesceArray, coalesceCount, w );
	assert( coalesceCount >= 2 );

	hash = HashCoalesceArray( coalesceArray, coalesceCount );

	for ( coalescedSurfProps = coalesceGlob.propsHash[hash]; coalescedSurfProps; coalescedSurfProps = coalescedSurfProps->next )
	{
		assert( coalescedSurfProps->coalesceChain );
		if ( CoalesceChainMatchesArray( coalescedSurfProps->coalesceChain, coalesceArray, coalesceCount ) )
			return coalescedSurfProps;
	}
	coalescedSurfProps = (triSurfProps_t *)malloc( sizeof( *coalescedSurfProps ) );
	memset( coalescedSurfProps, 0, sizeof( *coalescedSurfProps ) );
	Vec4Copy( props0->plane, coalescedSurfProps->plane );
	coalescedSurfProps->twoSided = ( props0->twoSided || props1->twoSided ) ? qtrue : qfalse;
	coalescedSurfProps->noDraw = ( props0->noDraw && props1->noDraw ) ? qtrue : qfalse;
	if ( props0->gridSize == 0 || props1->gridSize == 0 )
		coalescedSurfProps->gridSize = props0->gridSize + props1->gridSize;
	else
		coalescedSurfProps->gridSize = I_fmin( props0->gridSize, props1->gridSize );
	coalescedSurfProps->coalesceChain = BuildCoalesceChain( coalesceArray, coalesceCount );
	coalescedSurfProps->next = coalesceGlob.propsHash[hash];
	coalesceGlob.propsHash[hash] = coalescedSurfProps;
	return coalescedSurfProps;
}

#line 253
static void InitCoalesceLeaf( CoalesceNode *bspNode, CoalesceSurfLink *surfs )
{
	assert( bspNode );
	bspNode->axis = -1;
	bspNode->surfs = surfs;
}

static CoalesceNode *BuildCoalesceTree_r( const vec3_t mins, const vec3_t maxs, CoalesceSurfLink *surfs, int surfCount );

static bool SplitCoalesceNode( CoalesceSurfLink *surfs, int axis, CoalesceNode *bspNode, const vec3_t mins, const vec3_t maxs, int surfCount )
{
	float				dist;
	int					frontCount;
	int					backCount;
	CoalesceSurfLink	*link;
	CoalesceSurfLink	*next;
	CoalesceSurfLink	*frontSurfs;
	CoalesceSurfLink	*backSurfs;
	CoalesceSurfLink	*copy;
	int					side;
	vec3_t				frontMins;
	vec3_t				backMaxs;

	dist = ( mins[axis] + maxs[axis] ) * 0.5f;
	frontCount = 0;
	backCount = 0;
	for ( link = surfs; link; link = link->next )
	{
		side = CoalesceBoundsSide( link->surf->mins[axis], link->surf->maxs[axis], dist );
		if ( side != SIDE_FRONT )
			backCount++;
		if ( side != SIDE_BACK )
			frontCount++;
	}
	if ( frontCount == surfCount || backCount == surfCount )
		return false;
	frontSurfs = NULL;
	backSurfs = NULL;
	for ( link = surfs; link; link = next )
	{
		next = link->next;
		side = CoalesceBoundsSide( link->surf->mins[axis], link->surf->maxs[axis], dist );
		if ( side == SIDE_BACK )
		{
			link->next = backSurfs;
			backSurfs = link;
			continue;
		}
		if ( side == SIDE_CROSS )
		{
			copy = new CoalesceSurfLink;
			copy->surf = link->surf;
			copy->next = backSurfs;
			backSurfs = copy;
		}
		link->next = frontSurfs;
		frontSurfs = link;
	}
	Vec3Copy( mins, frontMins );
	frontMins[axis] = dist;
	Vec3Copy( maxs, backMaxs );
	backMaxs[axis] = dist;
	bspNode->axis = axis;
	bspNode->dist = dist;
	bspNode->children[SIDE_BACK] = BuildCoalesceTree_r( mins, backMaxs, backSurfs, backCount );
	bspNode->children[SIDE_FRONT] = BuildCoalesceTree_r( frontMins, maxs, frontSurfs, frontCount );
	return true;
}

static CoalesceNode *BuildCoalesceTree_r( const vec3_t mins, const vec3_t maxs, CoalesceSurfLink *surfs, int surfCount )
{
	CoalesceNode	*bspNode;
	int				axes[3];
	int				axisIndex;

	bspNode = new CoalesceNode;
	if ( surfCount <= COALESCE_LEAF_SURFS )
	{
		InitCoalesceLeaf( bspNode, surfs );
		return bspNode;
	}
	ChooseSplitAxes( mins, maxs, axes );
	for ( axisIndex = 0; axisIndex < 3; axisIndex++ )
	{
		if ( SplitCoalesceNode( surfs, axes[axisIndex], bspNode, mins, maxs, surfCount ) )
			return bspNode;
	}
	InitCoalesceLeaf( bspNode, surfs );
	return bspNode;
}

void BuildCoalesceTree( triSurf_t **listHead )
{
	vec3_t				mins;
	vec3_t				maxs;
	int					surfCount;
	CoalesceSurfLink	*surfs;
	triSurf_t			*surf;
	CoalesceSurfLink	*link;

	ClearBounds( mins, maxs );
	surfCount = 0;
	surfs = NULL;
	for ( surf = *listHead; surf; surf = surf->visGroupNext )
	{
		if ( surf->props->si->surfaceFlags & SURF_NODRAW )
			continue;
		WindingBounds( surf->verts.w, surf->mins, surf->maxs );
		ExpandBounds( surf->mins, surf->maxs, mins, maxs );
		surfCount++;
		link = new CoalesceSurfLink;
		link->surf = surf;
		link->next = surfs;
		surfs = link;
	}
	coalesceGlob.tree = BuildCoalesceTree_r( mins, maxs, surfs, surfCount );
	coalesceGlob.listHead = listHead;
}

#line 386
static void FreeCoalesceTree_r( CoalesceNode *node )
{
	CoalesceSurfLink	*link;

	assert( node );
	if ( node->axis == -1 )
	{
		while ( node->surfs )
		{
			link = node->surfs;
			node->surfs = link->next;
			delete link;
		}
	}
	else
	{
		FreeCoalesceTree_r( node->children[0] );
		FreeCoalesceTree_r( node->children[1] );
	}
	delete node;
}

static void FreeCoalesceTree( void )
{
	FreeCoalesceTree_r( coalesceGlob.tree );
	coalesceGlob.tree = NULL;
	coalesceGlob.listHead = NULL;
}

static bool CanMergeCoalesceSurfs( const triSurf_t *surf0, const triSurf_t *surf1 )
{
	if ( Vec3Dot( surf0->props->plane, surf1->props->plane ) < 0.99f )
		return false;
	if ( !BoundsOverlapEpsilon( surf0->mins, surf0->maxs, surf1->mins, surf1->maxs, COINCIDENT_EPSILON ) )
		return false;
	if ( !WindingIsOnPlane( surf0->verts.w, surf1->props->plane, surf1->props->plane[3], COINCIDENT_EPSILON ) )
		return false;
	if ( !WindingIsOnPlane( surf1->verts.w, surf0->props->plane, surf0->props->plane[3], COINCIDENT_EPSILON ) )
		return false;
	if ( surf0->props->twoSided || surf1->props->twoSided )
	{
		if ( WindingEdgeSeparates( surf0->verts.w, surf1->verts.w, surf0->props->plane, COINCIDENT_EPSILON ) )
			return false;
		if ( WindingEdgeSeparates( surf1->verts.w, surf0->verts.w, surf1->props->plane, COINCIDENT_EPSILON ) )
			return false;
	}
	else
	{
		if ( !WindingContainsWinding( surf0->verts.w, surf1->verts.w, surf0->props->plane, COINCIDENT_EPSILON ) )
			return false;
		if ( !WindingContainsWinding( surf1->verts.w, surf0->verts.w, surf1->props->plane, COINCIDENT_EPSILON ) )
			return false;
	}
	return true;
}

static void AddCoalesceSurf( const triVerts_t *verts, int auxElemSize, triSurfProps_t *props, triSurf_t *prev )
{
	triSurf_t	*surf;

	surf = InsertTriSurfAfter( *verts, auxElemSize, props, prev );
	WindingBounds( surf->verts.w, surf->mins, surf->maxs );
	ForEachCoalesceLeaf( coalesceGlob.tree, surf->mins, surf->maxs, AddSurfToCoalesceLeaf, surf );
}

#line 459
static triVerts_t ChopCoalesceSurf( triSurf_t *surf, winding_t *chop, const vec3_t normal, bool debug )
{
	triVerts_t	remaining;
	int			i;
	int			j;
	vec3_t		edge;
	vec4_t		plane;
	triVerts_t	front;
	triVerts_t	back;

	assert( surf );
	assert( chop );
	assert( normal );
	remaining = surf->verts;
	surf->verts.w = NULL;
	surf->verts.auxData = NULL;
	for ( i = 0, j = chop->numpoints - 1; i < chop->numpoints; j = i, i++ )
	{
		if ( !remaining.w )
			return remaining;
		Vec3Sub( chop->p[i], chop->p[j], edge );
		Vec3Cross( normal, edge, plane );
		if ( Vec3Normalize( plane ) == 0 )
		{
			FreeTriVerts( &remaining );
			return remaining;
		}
		plane[3] = Vec3Dot( plane, chop->p[j] );
		ClipTriVertsEpsilon( &remaining, surf->auxElemSize, plane, plane[3], COINCIDENT_EPSILON, &front, &back );
		if ( front.w )
			AddCoalesceSurf( &front, surf->auxElemSize, surf->props, surf );
		FreeTriVerts( &remaining );
		remaining = back;
	}
	return remaining;
}

#line 519
static void MergeCoalesceSurfs( triSurf_t *surf0, triSurf_t *surf1, bool debug )
{
	triVerts_t		copy0;
	triVerts_t		verts;
	triSurfProps_t	*props;

	assert( surf0 );
	assert( surf1 );
	sanityCheck( surf0->verts.w );
	sanityCheck( surf1->verts.w );
	sanityCheck( surf0->verts.w != surf1->verts.w );
	sanityCheck( surf0->props );
	sanityCheck( surf1->props );

#line 548
	assert( !CoplanarWindingsDisjoint( surf0->verts.w, surf1->verts.w, surf0->props->plane, -COINCIDENT_EPSILON ) );
	assert( !CoplanarWindingsDisjoint( surf0->verts.w, surf1->verts.w, surf1->props->plane, -COINCIDENT_EPSILON ) );
	ForEachCoalesceLeaf( coalesceGlob.tree, surf0->mins, surf0->maxs, RemoveSurfFromCoalesceLeaf, surf0 );
	ForEachCoalesceLeaf( coalesceGlob.tree, surf1->mins, surf1->maxs, RemoveSurfFromCoalesceLeaf, surf1 );
	copy0.w = CopyWinding( surf0->verts.w );
	verts = ChopCoalesceSurf( surf0, surf1->verts.w, surf1->props->plane, debug );
	if ( verts.w )
		FreeTriVerts( &verts );
	verts = ChopCoalesceSurf( surf1, copy0.w, surf0->props->plane, debug );
	if ( verts.w )
	{
		props = CoalesceSurfProps( surf0->props, surf1->props, verts.w );
		AddCoalesceSurf( &verts, surf0->auxElemSize, props, surf0 );
	}
	FreeWinding( copy0.w );
	surf0->verts.w = NULL;
	surf1->verts.w = NULL;
	UnlinkTriSurf( surf0, coalesceGlob.listHead );
	UnlinkTriSurf( surf1, coalesceGlob.listHead );
	FreeTriSurf( surf0 );
	FreeTriSurf( surf1 );
}

static int MergeCoalesceSurfsInLeaf( CoalesceNode *leaf, triSurf_t *surf )
{
	CoalesceSurfLink	*link;
	CoalesceSurfLink	*next;

	for ( link = leaf->surfs; link; link = next )
	{
		next = link->next;
		if ( surf == link->surf )
			continue;
		if ( !CanMergeCoalesceSurfs( surf, link->surf ) )
			continue;
		MergeCoalesceSurfs( surf, link->surf, surf == (triSurf_t *)0x512D0700 && link->surf == (triSurf_t *)0x5383FFA8 );
		return 1;
	}
	return 0;
}

#line 650
static void ValidateVisGroupList( triSurf_t **listHead )
{
	triSurf_t	*surf;

	assert( listHead );
	surf = *listHead;
	if ( !surf )
		return;
	assert( surf->visGroupPrev == NULL );
	for ( ; surf->visGroupNext; surf = surf->visGroupNext )
	{
		assert( surf->visGroupNext->visGroupPrev == surf );
	}
}

void CoalesceTriSurfs( triSurf_t **listHead )
{
	triSurf_t	**link;

	ValidateVisGroupList( listHead );
	BuildCoalesceTree( listHead );
	link = listHead;
	while ( *link )
	{
		if ( ForEachCoalesceLeaf( coalesceGlob.tree, (*link)->mins, (*link)->maxs, MergeCoalesceSurfsInLeaf, *link ) != 1 )
			link = &(*link)->visGroupNext;
	}
	FreeCoalesceTree();
}
