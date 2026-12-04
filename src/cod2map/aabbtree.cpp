#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"

#include "../src/universal/assertive.h"
#include "aabbtree.h"
#include <float.h>
#include <limits.h>

// aabbtree.cpp: generic axis-aligned bounding box tree builder. Split planes are picked from the
// sorted item extents and weighted by volume; the scratch item lists hold up to 0x8000 entries and
// every tree gets a name and a running number (aabbTreeCount) for its diagnostics.

static int		aabbTreeCount;
static float	*g_aabbSplitMaxLimits = NULL;
static float	*g_aabbSplitMinLimits = NULL;
static float	*g_aabbSplitPointLimits = NULL;

__inline int FastRound( float value );
__inline int FastCeil( float value );

static void CreateAabbSubTrees( GenericAabbTree *parent, const GenericAabbTreeOptions *options, int *indices, int first, int count );

static int compare_floats( const void *a, const void *b )
{
	const float left = *(const float *)a;
	const float right = *(const float *)b;
	float delta = left - right;
	if ( delta < 0 )
		return -1;
	if ( delta > 0 )
		return 1;
	return 0;
}

#line 42
#line 47
static int PickAabbSplitPlane( float ( *mins )[3], float ( *maxs )[3], int *indices, int count, int *splitAxis, float *splitDistance )
{
	float	totalMin[3];
	float	totalMax[3];
	int		axisWeights[3];
	int		item;
	int		shortest;
	int		axis;
	int		bestScore;
	int		limitCount;
	int		pointCount;
	int		sideBackCount;
	int		sideFrontCount;
	int		sideSplitCount;
	int		sideOnCount;
	int		minIndex;
	int		maxIndex;
	int		pointIndex;
	int		entering;
	int		oldOn;
	float	next;
	float	distance;
	int		score;

	ClearBounds( totalMin, totalMax );
	for ( item = 0; item < count; item++ )
		ExpandBounds( mins[indices[item]], maxs[indices[item]], totalMin, totalMax );
	shortest = 0;
	if ( totalMax[1] - totalMin[1] < totalMax[0] - totalMin[0] )
		shortest = 1;
	if ( totalMax[2] - totalMin[2] < totalMax[shortest] - totalMin[shortest] )
		shortest = 2;
	for ( axis = 0; axis < 3; axis++ )
		axisWeights[axis] = FastCeil( ( totalMax[axis] - totalMin[axis] + 1.0f ) * 10.0f / ( totalMax[shortest] - totalMin[shortest] + 1.0f ) );
	bestScore = INT_MIN;
	for ( axis = 0; axis < 3; axis++ )
	{
		limitCount = 0;
		pointCount = 0;
		for ( item = 0; item < count; item++ )
		{
			if ( mins[indices[item]][axis] == maxs[indices[item]][axis] )
			{
				g_aabbSplitPointLimits[pointCount++] = mins[indices[item]][axis];
			}
			else
			{
				g_aabbSplitMinLimits[limitCount] = mins[indices[item]][axis];
				g_aabbSplitMaxLimits[limitCount] = maxs[indices[item]][axis];
				limitCount++;
			}
		}
		qsort( g_aabbSplitMinLimits, limitCount, sizeof( float ), compare_floats );
		qsort( g_aabbSplitMaxLimits, limitCount, sizeof( float ), compare_floats );
		qsort( g_aabbSplitPointLimits, pointCount, sizeof( float ), compare_floats );
		sideFrontCount = 0;
		sideBackCount = count;
		sideSplitCount = 0;
		sideOnCount = 0;
		minIndex = 0;
		maxIndex = 0;
		pointIndex = 0;
		entering = 0;
		oldOn = 0;
		next = I_fmin( g_aabbSplitMinLimits[0], g_aabbSplitPointLimits[0] );
		while ( next < FLT_MAX )
		{
			distance = next;
			next = FLT_MAX;
			sideSplitCount += entering;
			sideBackCount -= entering;
			entering = 0;
			while ( minIndex < limitCount && g_aabbSplitMinLimits[minIndex] == distance )
			{
				entering++;
				minIndex++;
			}
			if ( minIndex < limitCount && g_aabbSplitMinLimits[minIndex] < next )
				next = g_aabbSplitMinLimits[minIndex];
			while ( maxIndex < limitCount && g_aabbSplitMaxLimits[maxIndex] == distance )
			{
				sideFrontCount++;
				sideSplitCount--;
				maxIndex++;
			}
			if ( maxIndex < limitCount && g_aabbSplitMaxLimits[maxIndex] < next )
				next = g_aabbSplitMaxLimits[maxIndex];
			sideFrontCount += oldOn;
			sideOnCount -= oldOn;
			oldOn = 0;
			while ( pointIndex < pointCount && g_aabbSplitPointLimits[pointIndex] == distance )
			{
				oldOn++;
				pointIndex++;
			}
			sideOnCount += oldOn;
			sideBackCount -= oldOn;
			if ( pointIndex < pointCount && g_aabbSplitPointLimits[pointIndex] < next )
				next = g_aabbSplitPointLimits[pointIndex];
			assert( sideFrontCount + sideBackCount + sideSplitCount + sideOnCount == count );
			assert( sideFrontCount >= 0 );
			assert( sideBackCount >= 0 );
			assert( sideSplitCount >= 0 );
			assert( sideOnCount >= 0 );
			if ( sideFrontCount > 1 && sideBackCount > 1 )
			{
				score = axisWeights[axis] - 4 * sideSplitCount - sideOnCount + count - abs( sideFrontCount - sideBackCount );
				if ( sideOnCount == 0 && sideSplitCount == 0 && entering == 0 )
				{
					float gap = next - distance;
					score += FastRound( gap );
				}
				if ( score > bestScore )
				{
					bestScore = score;
					*splitAxis = axis;
					if ( sideOnCount == 0 && sideSplitCount == 0 && entering == 0 )
						*splitDistance = ( distance + next ) * 0.5f;
					else
						*splitDistance = distance;
				}
			}
		}
	}
	return bestScore != INT_MIN;
}

#line 171
static float AddedVolume( const float addedmins[3], const float addedmaxs[3], const float mins[3], const float maxs[3] )
{
	float	expandedMins[3];
	float	expandedMaxs[3];
	float	expandedVolume;
	float	baseVolume;

	Vec3Copy( mins, expandedMins );
	Vec3Copy( maxs, expandedMaxs );
	ExpandBounds( addedmins, addedmaxs, expandedMins, expandedMaxs );
	expandedVolume = ( expandedMaxs[0] - expandedMins[0] ) * ( expandedMaxs[1] - expandedMins[1] ) * ( expandedMaxs[2] - expandedMins[2] );
	baseVolume = ( maxs[0] - mins[0] ) * ( maxs[1] - mins[1] ) * ( maxs[2] - mins[2] );
	return expandedVolume - baseVolume;
}

static int SplitAabbTree( int count, const GenericAabbTreeOptions *options, int *remap, int *midStart, int *lastStart )
{
	float	( *mins )[3];
	float	( *maxs )[3];
	int		splitAxis;
	float	splitDist;
	float	bounds[2][2][3];
	int		bot, top, mid;
	int		swapCache;

	mins = options->mins;
	maxs = options->maxs;
	if ( !PickAabbSplitPlane( mins, maxs, remap, count, &splitAxis, &splitDist ) )
		return 0;

	ClearBounds( bounds[0][0], bounds[0][1] );
	ClearBounds( bounds[1][0], bounds[1][1] );

	bot = 0;
	top = count - 1;
	while ( bot <= top )
	{
		while ( bot <= top && maxs[remap[bot]][splitAxis] <= splitDist && mins[remap[bot]][splitAxis] < splitDist )
		{
			ExpandBounds( mins[remap[bot]], maxs[remap[bot]], bounds[0][0], bounds[0][1] );
			bot++;
		}
		while ( bot <= top && mins[remap[top]][splitAxis] >= splitDist && maxs[remap[top]][splitAxis] > splitDist )
		{
			ExpandBounds( mins[remap[top]], maxs[remap[top]], bounds[1][0], bounds[1][1] );
			top--;
		}
		if ( bot > top )
			break;
		if ( ( mins[remap[bot]][splitAxis] >= splitDist && maxs[remap[bot]][splitAxis] > splitDist )
			|| ( maxs[remap[top]][splitAxis] <= splitDist && mins[remap[top]][splitAxis] < splitDist ) )
		{
			swapCache = remap[bot];
			remap[bot] = remap[top];
			remap[top] = swapCache;
			continue;
		}
		for ( mid = bot; mid < top; mid++ )
		{
			if ( mins[remap[mid]][splitAxis] >= splitDist && maxs[remap[mid]][splitAxis] > splitDist )
			{
				swapCache = remap[mid];
				remap[mid] = remap[top];
				remap[top] = swapCache;
				break;
			}
			else if ( maxs[remap[mid]][splitAxis] <= splitDist && mins[remap[mid]][splitAxis] < splitDist )
			{
				swapCache = remap[mid];
				remap[mid] = remap[bot];
				remap[bot] = swapCache;
				break;
			}
		}
		if ( mid == top )
			break;
	}

	if ( bot <= top )
	{
		if ( bot < options->minItemsPerLeaf || top - bot + 1 < options->minItemsPerLeaf || count - top - 1 < options->minItemsPerLeaf )
		{
			while ( bot <= top )
			{
				while ( bot <= top
					&& AddedVolume( mins[remap[bot]], maxs[remap[bot]], bounds[0][0], bounds[0][1] )
						<= AddedVolume( mins[remap[bot]], maxs[remap[bot]], bounds[1][0], bounds[1][1] ) )
				{
					ExpandBounds( mins[remap[bot]], maxs[remap[bot]], bounds[0][0], bounds[0][1] );
					bot++;
				}
				while ( bot <= top
					&& AddedVolume( mins[remap[top]], maxs[remap[top]], bounds[1][0], bounds[1][1] )
						<= AddedVolume( mins[remap[top]], maxs[remap[top]], bounds[0][0], bounds[0][1] ) )
				{
					ExpandBounds( mins[remap[top]], maxs[remap[top]], bounds[1][0], bounds[1][1] );
					top--;
				}
				if ( bot < top )
				{
					swapCache = remap[bot];
					remap[bot] = remap[top];
					remap[top] = swapCache;
					bot++;
					top--;
				}
				else if ( bot == top )
				{
					if ( bot + bot < count )
						bot++;
					else
						top--;
				}
			}
		}
	}

	if ( !bot || bot == count )
		return 0;

	*midStart = bot;
	*lastStart = top + 1;
	return 1;
}

#line 364
static void BuildAabbTree_r( GenericAabbTree *tree, const GenericAabbTreeOptions *options, int *indices )
{
	int				left, right;
	GenericAabbTree	*children;
	int				child;

	assert( tree->itemCount );

	tree->firstChild = aabbTreeCount;
	tree->childCount = 0;

	if ( tree->itemCount <= options->maxLeafItems )
		return;

	int itemCount = tree->itemCount;
	if ( !SplitAabbTree( itemCount, options, indices, &left, &right ) )
		return;

	children = &options->nodes[aabbTreeCount];
#line 382
	sanityCheck( tree->firstChild == aabbTreeCount );
	CreateAabbSubTrees( tree, options, indices, 0, left );
	if ( left < right )
	{
		int middleCount = right - left;
		CreateAabbSubTrees( tree, options, indices, left, middleCount );
	}
	int lastCount = tree->itemCount - right;
	CreateAabbSubTrees( tree, options, indices, right, lastCount );
	tree->childCount = aabbTreeCount - tree->firstChild;
	for ( child = 0; child < tree->childCount; child++ )
	{
		GenericAabbTree *childTree = &children[child];
		int *childIndices = indices + children[child].firstItem - tree->firstItem;
		BuildAabbTree_r( childTree, options, childIndices );
	}
}

#line 392
static GenericAabbTree *AllocAabbTreeNode( const GenericAabbTreeOptions *options )
{
	GenericAabbTree	*nodes;

	int maxNodes = options->maxNodes;
	if ( aabbTreeCount == maxNodes )
		Error( "More than %i AABB nodes needed\n", maxNodes );
	nodes = options->nodes;
	aabbTreeCount++;
	return &nodes[aabbTreeCount - 1];
}

#line 403
static void CreateAabbSubTrees( GenericAabbTree *parent, const GenericAabbTreeOptions *options, int *indices, int first, int count )
{
	int				midStart;
	int				lastStart;
	GenericAabbTree	*child;

	int maxLeafItems = options->maxLeafItems;
	if ( count > maxLeafItems && SplitAabbTree( count, options, indices + first, &midStart, &lastStart ) )
	{
		child = AllocAabbTreeNode( options );
		child->firstItem = parent->firstItem + first;
		child->itemCount = midStart;
		if ( midStart < lastStart )
		{
			child = AllocAabbTreeNode( options );
			child->firstItem = parent->firstItem + first + midStart;
			child->itemCount = lastStart - midStart;
		}
		child = AllocAabbTreeNode( options );
		child->firstItem = parent->firstItem + first + lastStart;
		child->itemCount = count - lastStart;
	}
	else
	{
		child = AllocAabbTreeNode( options );
		child->firstItem = parent->firstItem + first;
		child->itemCount = count;
	}
}

#line 432
int BuildAabbTree( const GenericAabbTreeOptions *options )
{
	struct
	{
		float	minLimits[0x8000];
		float	maxLimits[0x8000];
		float	pointLimits[0x8000];
		int		indices[0x8000];
	} scratch;
	int		*indices;
	int		item;
	unsigned char	*items;
	float	( *bounds )[3];

	if ( (unsigned)options->itemCount <= 0x8000 )
	{
		indices = scratch.indices;
		g_aabbSplitMinLimits = scratch.minLimits;
		g_aabbSplitMaxLimits = scratch.maxLimits;
		g_aabbSplitPointLimits = scratch.pointLimits;
	}
	else
	{
		indices = new int[options->itemCount];
		g_aabbSplitMinLimits = new float[options->itemCount];
		g_aabbSplitMaxLimits = new float[options->itemCount];
		g_aabbSplitPointLimits = new float[options->itemCount];
	}
	for ( item = 0; item < options->itemCount; item++ )
		indices[item] = item;
	options->nodes[0].firstItem = 0;
	options->nodes[0].itemCount = options->itemCount;
	aabbTreeCount = 1;
	GenericAabbTree *root = options->nodes;
	BuildAabbTree_r( root, options, indices );
	items = new unsigned char[options->itemSize * options->itemCount];
	int copyBytes = options->itemSize * options->itemCount;
	const void *sourceItems = options->items;
	memcpy( items, sourceItems, copyBytes );
	for ( item = 0; item < options->itemCount; item++ )
	{
		const unsigned char *source = items + indices[item] * options->itemSize;
		unsigned char *dest = (unsigned char *)options->items + item * options->itemSize;
		const size_t itemBytes = options->itemSize;
		memcpy( dest, source, itemBytes );
	}
	delete[] items;
	if ( options->reorderBounds )
	{
		bounds = new float[options->itemCount][3];
		memcpy( bounds, options->mins, options->itemCount * sizeof( *bounds ) );
		for ( item = 0; item < options->itemCount; item++ )
			Vec3Copy( bounds[indices[item]], options->mins[item] );
		memcpy( bounds, options->maxs, options->itemCount * sizeof( *bounds ) );
		for ( item = 0; item < options->itemCount; item++ )
			Vec3Copy( bounds[indices[item]], options->maxs[item] );
		delete[] bounds;
	}
	if ( indices != scratch.indices )
	{
		delete[] indices;
		delete[] g_aabbSplitMinLimits;
		delete[] g_aabbSplitMaxLimits;
		delete[] g_aabbSplitPointLimits;
	}
	return aabbTreeCount;
}

#line 492
#include "../common/q_round.h"
