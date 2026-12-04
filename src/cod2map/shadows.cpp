#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "aabbtree.h"
#include "../common/q_round.h"
#include <float.h>

// shadows.cpp: shadow caster triangles, vertex partitions, shadow clusters and the shadow AABB trees.
// Type, field and function names are GUESSED unless an assert text names them (shadowGlob.aabbPool,
// shadowGlob.aabbCount, shadowGlob.vertPartition, aabb->parent/firstChild/nextSibling/prevSibling, aabb->category,
// OCC_CASTS_SHARED, SHADOWTRI_USE_NEVER, tri->indices/firstVertex/partitionId, shadowVertCount).

#define	MAX_SHADOW_TRIS				0x100000
#define	SHADOW_VERT_HASH_SIZE		0x100000
#define	MAX_SHADOW_CLUSTER_VERTS	0x10000

enum
{
	SHADOWTRI_USE_NEVER
};

enum
{
	OCC_CASTS_UNKNOWN,
	OCC_CASTS_SHARED,
	OCC_CASTS_UNIQUE,
	OCC_CASTS_NONE
};

struct ShadowAabb
{
	int					category;
	int					clusterIndex;
	ShadowAabb			*parent;
	ShadowAabb			*firstChild;
	ShadowAabb			*nextSibling;
	ShadowAabb			*prevSibling;
	int					firstTri;
	int					triCount;
	vec3_t				mins;
	vec3_t				maxs;
};

struct ShadowTri
{
	int					partitionId;
	int					clusterIndex;
	int					firstVertex;
	int					indices[3];
};

struct ShadowPartition
{
	int					vertCount;
	int					firstVert;
	int					partitionId;
	vec3_t				mins;
	vec3_t				maxs;
};

struct ShadowExtraTri
{
	int					usage;
	vec3_t				xyz[3];
	ShadowExtraTri		*next;
};

static struct
{
	int					shadowcasterSortKey;
	int					*materialCategory;
	ShadowTri			*tris;
	int					triCount;
	ShadowAabb			*aabbPool;
	ShadowAabb			*aabbList;
	int					aabbCount;
	int					*vertHash;
	int					*vertPartition;
	ShadowPartition		*partitions;
	ShadowPartition		**partitionsByMaxs;
	ShadowPartition		**partitionsByMins;
	int					sortAxis;
	int					partitionCount;
	int					*clusterVertCount;
	ShadowExtraTri		*extraTris;
} shadowGlob;

int EmitShadowCluster( int firstVert, int vertCount )
{
	int		clusterIndex;

	if ( shadowClusterCount == MAX_MAP_SHADOW_CLUSTERS )
		Error( "MAX_MAP_SHADOW_CLUSTERS (%i) exceeded\n", MAX_MAP_SHADOW_CLUSTERS );
	clusterIndex = shadowClusterCount++;
	shadowClusters[clusterIndex].firstVert = firstVert;
	shadowClusters[clusterIndex].vertCount = vertCount;
	return clusterIndex;
}

int EmitShadowSource( int firstAabbIndex, int aabbCount )
{
	int		sourceIndex;

	if ( shadowSourceCount == MAX_MAP_SHADOW_SOURCES )
		Error( "MAX_MAP_SHADOW_CLUSTERS (%i) exceeded\n", MAX_MAP_SHADOW_SOURCES );
	sourceIndex = shadowSourceCount++;
	shadowSources[sourceIndex].firstAabbIndex = firstAabbIndex;
	shadowSources[sourceIndex].aabbCount = aabbCount;
	return sourceIndex;
}

static ShadowAabb *AllocShadowAabb( void )
{
	ShadowAabb	*aabb;

	if ( shadowGlob.aabbCount == MAX_MAP_SHADOW_AABBS )
		Error( "MAX_MAP_SHADOW_AABBS (%i) exceeded\n", MAX_MAP_SHADOW_AABBS );
	aabb = &shadowGlob.aabbPool[shadowGlob.aabbCount++];
	memset( aabb, 0, sizeof( *aabb ) );
	return aabb;
}

#line 157
static void UnlinkShadowAabb( ShadowAabb *aabb )
{
	assert( aabb );

	if ( aabb->nextSibling )
		aabb->nextSibling->prevSibling = aabb->prevSibling;
	if ( aabb->prevSibling )
		aabb->prevSibling->nextSibling = aabb->nextSibling;
	else if ( aabb->parent )
		aabb->parent->firstChild = aabb->nextSibling;
	else
		shadowGlob.aabbList = aabb->nextSibling;

	aabb->parent = NULL;
	aabb->nextSibling = NULL;
	aabb->prevSibling = NULL;
}

#line 177
static void LinkShadowAabb( ShadowAabb *parent, ShadowAabb *aabb )
{
	assert( aabb );
	assert( aabb->parent == NULL );
	assert( aabb->nextSibling == NULL );
	assert( aabb->prevSibling == NULL );

	if ( parent )
	{
		aabb->nextSibling = parent->firstChild;
		parent->firstChild = aabb;
	}
	else
	{
		aabb->nextSibling = shadowGlob.aabbList;
		shadowGlob.aabbList = aabb;
	}

	if ( aabb->nextSibling )
		aabb->nextSibling->prevSibling = aabb;
	sanityCheck( aabb->prevSibling == NULL );
	aabb->parent = parent;
}


static int GetMaterialShadowCategory( int materialIndex )
{
	shaderInfo_t	*si;

	assert( materialIndex >= 0 );
	assert( materialIndex < MAX_MAP_MATERIALS );
	if ( !shadowGlob.materialCategory[materialIndex] )
	{
		si = ShaderInfoForShader( dshaders[materialIndex].material );
		assert( si );
		if ( si->sortKey == shadowGlob.shadowcasterSortKey )
			shadowGlob.materialCategory[materialIndex] = OCC_CASTS_SHARED;
		else if ( si->sortKey )
			shadowGlob.materialCategory[materialIndex] = OCC_CASTS_UNIQUE;
		else
			shadowGlob.materialCategory[materialIndex] = OCC_CASTS_NONE;
	}
	return shadowGlob.materialCategory[materialIndex];
}

static bool ShadowPlaneFromPoints( vec4_t plane, const vec3_t a, const vec3_t b, const vec3_t c )
{
	if ( !PlaneFromPoints( plane, a, b, c ) )
		return false;
	plane[3] = -plane[3];
	return true;
}

static void TriangleSoupBounds( const dtriangleSoup_t *soup, vec3_t mins, vec3_t maxs )
{
	int					index;
	const dvertex_t		*verts;
	const unsigned short	*indexes;

	ClearBounds( mins, maxs );
	indexes = &drawIndexes[soup->firstIndex];
	verts = &bspVertices[soup->firstVertex];
	for ( index = 0; index < soup->indexCount; index++ )
		AddPointToBounds( verts[indexes[index]].xyz, mins, maxs );
}

static int ComparePartitionsByMaxs( const void *e0, const void *e1 )
{
	const ShadowPartition	*p0;
	const ShadowPartition	*p1;
	float					diff;

	p0 = *(const ShadowPartition **)e0;
	p1 = *(const ShadowPartition **)e1;
	diff = p0->maxs[shadowGlob.sortAxis] - p1->maxs[shadowGlob.sortAxis];
	if ( diff == 0 )
		diff = p0->mins[shadowGlob.sortAxis] - p1->mins[shadowGlob.sortAxis];
	if ( diff < 0 )
		return -1;
	return diff > 0;
}

static int ComparePartitionsByMins( const void *e0, const void *e1 )
{
	const ShadowPartition	*p0;
	const ShadowPartition	*p1;
	float					diff;

	p0 = *(const ShadowPartition **)e0;
	p1 = *(const ShadowPartition **)e1;
	diff = p0->mins[shadowGlob.sortAxis] - p1->mins[shadowGlob.sortAxis];
	if ( diff == 0 )
		diff = p0->maxs[shadowGlob.sortAxis] - p1->maxs[shadowGlob.sortAxis];
	if ( diff < 0 )
		return -1;
	return diff > 0;
}

void AddShadowTri( const vec3_t xyz[3] );

static void AddShadowTriIfFacing( const vec4_t lightPlane, const vec3_t xyz[3] );

#line 312
static void AddTriangleSoupShadowTris( int soupIndex, const vec4_t lightPlane )
{
	const dtriangleSoup_t	*soup;
	int						category;
	ShadowAabb				*aabb;
	const dvertex_t			*verts;
	const unsigned short	*indexes;
	int						index;
	vec3_t					xyz[3];

	soup = &diskTriSoups[soupIndex];
	category = GetMaterialShadowCategory( soup->materialIndex );
	if ( category == OCC_CASTS_NONE )
		return;
	if ( category == OCC_CASTS_UNIQUE )
	{
		aabb = AllocShadowAabb();
		sanityCheck( aabb );
		aabb->firstTri = soupIndex;
		aabb->category = OCC_CASTS_UNIQUE;
		aabb->clusterIndex = 0;
		TriangleSoupBounds( soup, aabb->mins, aabb->maxs );
		LinkShadowAabb( NULL, aabb );
		return;
	}
	sanityCheckWithInt( category == OCC_CASTS_SHARED, category );
	verts = &bspVertices[soup->firstVertex];
	indexes = &drawIndexes[soup->firstIndex];
	for ( index = 0; index < soup->indexCount; index += 3 )
	{
		Vec3Copy( verts[indexes[index + 0]].xyz, xyz[0] );
		Vec3Copy( verts[indexes[index + 1]].xyz, xyz[1] );
		Vec3Copy( verts[indexes[index + 2]].xyz, xyz[2] );
		AddShadowTriIfFacing( lightPlane, xyz );
	}
}

#line 381
int ChooseSplitAxes( const vec3_t mins, const vec3_t maxs, int splitAxis[3] )
{
	vec3_t	size;

	Vec3Sub( maxs, mins, size );
	if ( size[0] > size[1] )
	{
		splitAxis[0] = 0;
		splitAxis[1] = 1;
	}
	else
	{
		splitAxis[0] = 1;
		splitAxis[1] = 0;
	}
	if ( size[2] > size[splitAxis[1]] )
	{
		splitAxis[2] = splitAxis[1];
		if ( size[2] > size[splitAxis[0]] )
		{
			splitAxis[1] = splitAxis[0];
			splitAxis[0] = 2;
		}
		else
		{
			splitAxis[1] = 2;
		}
	}
	else
	{
		splitAxis[2] = 2;
	}
	if ( size[splitAxis[2]] != 0 )
		return 3;
	if ( size[splitAxis[1]] != 0 )
		return 2;
	assert( size[splitAxis[0]] );
	return 1;
}

void PartitionShadowVerts( int partitionCount, int vertCount, int partitionId, const vec3_t mins, const vec3_t maxs );

#line 461
bool SplitShadowPartition( int partitionCount, int vertCount, int partitionId, int axis )
{
	int					partitionIndex;
	int					usedPartitionCount;
	ShadowPartition		*partition;
	int					frontIndex;
	int					backIndex;
	int					frontId;
	int					backId;
	int					frontVertCount;
	int					backVertCount;
	vec3_t				frontMins;
	vec3_t				frontMaxs;
	vec3_t				backMins;
	vec3_t				backMaxs;

	usedPartitionCount = 0;
	for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
	{
		partition = &shadowGlob.partitions[partitionIndex];
		if ( partition->partitionId == partitionId )
		{
			shadowGlob.partitionsByMaxs[usedPartitionCount] = partition;
			shadowGlob.partitionsByMins[usedPartitionCount] = partition;
			usedPartitionCount++;
		}
	}
	assertWithInt( usedPartitionCount > 1, usedPartitionCount );

	shadowGlob.sortAxis = axis;
	qsort( shadowGlob.partitionsByMaxs, usedPartitionCount, sizeof( shadowGlob.partitionsByMaxs[0] ), ComparePartitionsByMaxs );
	qsort( shadowGlob.partitionsByMins, usedPartitionCount, sizeof( shadowGlob.partitionsByMins[0] ), ComparePartitionsByMins );
	frontId = shadowGlob.partitionCount;
	frontVertCount = 0;
	backVertCount = 0;
	backId = shadowGlob.partitionCount + 1;
	frontIndex = 0;
	backIndex = 0;
	ClearBounds( frontMins, frontMaxs );
	ClearBounds( backMins, backMaxs );
	for ( ;; )
	{
		while ( backVertCount >= frontVertCount )
		{
			assert( frontIndex < usedPartitionCount );
			partition = shadowGlob.partitionsByMaxs[frontIndex++];
			if ( partition->partitionId != partitionId )
				continue;

			ExpandBounds( partition->mins, partition->maxs, frontMins, frontMaxs );
			partition->partitionId = frontId;
			frontVertCount += partition->vertCount;
			if ( frontVertCount + backVertCount == vertCount )
				goto done;
		}

		do
		{
			assert( backIndex < usedPartitionCount );
			partition = shadowGlob.partitionsByMins[backIndex++];
			if ( partition->partitionId != partitionId )
				continue;

			ExpandBounds( partition->mins, partition->maxs, backMins, backMaxs );
			backVertCount += partition->vertCount;
			partition->partitionId = backId;
			if ( frontVertCount + backVertCount == vertCount )
				goto done;
		}
		while ( backVertCount <= frontVertCount );
	}
done:
	shadowGlob.partitionCount += 2;
	PartitionShadowVerts( partitionCount, frontVertCount, frontId, frontMins, frontMaxs );
	PartitionShadowVerts( partitionCount, backVertCount, backId, backMins, backMaxs );
	return true;
}

void PartitionShadowVerts( int partitionCount, int vertCount, int partitionId, const vec3_t mins, const vec3_t maxs )
{
	int		splitAxis[3];
	int		axisCount;
	int		axisIndex;
	int		axis;

	if ( vertCount <= MAX_SHADOW_CLUSTER_VERTS )
		return;
	axisCount = ChooseSplitAxes( mins, maxs, splitAxis );
	for ( axisIndex = 0; axisIndex < axisCount; axisIndex++ )
	{
		axis = splitAxis[axisIndex];
		if ( SplitShadowPartition( partitionCount, vertCount, partitionId, axis ) )
			return;
	}
	Error( "Partitioning shadow verts failed\n" );
}

static int CompareClusterVertCounts( const void *e0, const void *e1 )
{
	int count[2] = { shadowGlob.clusterVertCount[*(const int *)e0], shadowGlob.clusterVertCount[*(const int *)e1] };
	return count[1] - count[0];
}

#line 573
void BuildShadowClusters( int partitionCount )
{
	int		partitionIndex;
	int		*order;
	int		orderIndex;
	int		mergeIndex;
	int		vertCount;
	int		mergeVertCount;
	int		*clusterFirstVert;
	int		*clusterIndex;
	int		overallFirstVert;
	ShadowPartition	*partition;

	shadowGlob.clusterVertCount = new int[shadowGlob.partitionCount];
	memset( shadowGlob.clusterVertCount, 0, sizeof( int ) * shadowGlob.partitionCount );
	for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
		shadowGlob.clusterVertCount[shadowGlob.partitions[partitionIndex].partitionId] += shadowGlob.partitions[partitionIndex].vertCount;

	order = new int[shadowGlob.partitionCount];
	for ( orderIndex = 0; orderIndex < shadowGlob.partitionCount; orderIndex++ )
		order[orderIndex] = orderIndex;

restart:
	qsort( order, shadowGlob.partitionCount, sizeof( order[0] ), CompareClusterVertCounts );
	for ( orderIndex = 0; orderIndex < shadowGlob.partitionCount; orderIndex++ )
	{
		vertCount = shadowGlob.clusterVertCount[order[orderIndex]];
		if ( !vertCount )
			break;
		for ( mergeIndex = orderIndex + 1; mergeIndex < shadowGlob.partitionCount; mergeIndex++ )
		{
			mergeVertCount = shadowGlob.clusterVertCount[order[mergeIndex]];
			if ( !mergeVertCount )
				break;
			if ( vertCount + mergeVertCount <= MAX_SHADOW_CLUSTER_VERTS )
			{
				for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
				{
					if ( shadowGlob.partitions[partitionIndex].partitionId == order[mergeIndex] )
						shadowGlob.partitions[partitionIndex].partitionId = order[orderIndex];
				}
				shadowGlob.clusterVertCount[order[orderIndex]] += shadowGlob.clusterVertCount[order[mergeIndex]];
				shadowGlob.clusterVertCount[order[mergeIndex]] = 0;
				goto restart;
			}
		}
	}
	delete[] order;

	clusterFirstVert = new int[shadowGlob.partitionCount];
	clusterIndex = new int[shadowGlob.partitionCount];
	overallFirstVert = 0;
	for ( orderIndex = 0; orderIndex < shadowGlob.partitionCount; orderIndex++ )
	{
		if ( !shadowGlob.clusterVertCount[orderIndex] )
			continue;
		clusterIndex[orderIndex] = EmitShadowCluster( overallFirstVert, shadowGlob.clusterVertCount[orderIndex] );
		clusterFirstVert[orderIndex] = overallFirstVert;
		overallFirstVert += shadowGlob.clusterVertCount[orderIndex];
	}
	sanityCheck( overallFirstVert == shadowVertCount );
	for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
	{
		partition = &shadowGlob.partitions[partitionIndex];
		partition->firstVert = clusterFirstVert[partition->partitionId];
		partition->partitionId = clusterIndex[partition->partitionId];
	}
	delete[] clusterFirstVert;
	delete[] clusterIndex;
	delete[] shadowGlob.clusterVertCount;
}

static int CompareShadowVertsByPartition( const void *e0, const void *e1 );
int FloodVertPartition_r( int partitionId, int oldPartitionId, int triCount, int count );
static int CompareInts( const void *e0, const void *e1 );

#line 671
void ClusterShadowVerts( int partitionCount )
{
	int					partitionIndex;
	ShadowPartition		*partition;
	int					*vertMap;
	int					*vertOrder;
	int					vertIndex;
	vec3_t				mins;
	vec3_t				maxs;
	int					triIndex;
	ShadowTri			*tri;
	vec3_t				*oldVerts;

	shadowGlob.partitionsByMaxs = new ShadowPartition *[partitionCount];
	shadowGlob.partitionsByMins = new ShadowPartition *[partitionCount];
	shadowGlob.partitions = new ShadowPartition[partitionCount];
	for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
	{
		partition = &shadowGlob.partitions[partitionIndex];
		partition->partitionId = 0;
		partition->vertCount = 0;
		ClearBounds( partition->mins, partition->maxs );
	}

	shadowGlob.partitionCount = 1;
	vertMap = new int[shadowVertCount];
	vertOrder = new int[shadowVertCount];
	for ( vertIndex = 0; vertIndex < shadowVertCount; vertIndex++ )
	{
		vertOrder[vertIndex] = vertIndex;
		partition = &shadowGlob.partitions[shadowGlob.vertPartition[vertIndex]];
		partition->partitionId = shadowGlob.partitionCount;
		partition->vertCount++;
		AddPointToBounds( shadowVerts[vertIndex], partition->mins, partition->maxs );
		if ( partition->vertCount > MAX_SHADOW_CLUSTER_VERTS )
			Error( "more than %i contiguous shadow-casting vertex positions", MAX_SHADOW_CLUSTER_VERTS );
	}

	ClearBounds( mins, maxs );
	for ( partitionIndex = 0; partitionIndex < partitionCount; partitionIndex++ )
	{
		if ( shadowGlob.partitions[partitionIndex].vertCount )
			ExpandBounds( shadowGlob.partitions[partitionIndex].mins, shadowGlob.partitions[partitionIndex].maxs, mins, maxs );
	}
	shadowGlob.partitionCount++;
	PartitionShadowVerts( partitionCount, shadowVertCount, shadowGlob.partitionCount - 1, mins, maxs );
	BuildShadowClusters( partitionCount );

	qsort( vertOrder, shadowVertCount, sizeof( vertOrder[0] ), CompareShadowVertsByPartition );
	for ( vertIndex = 0; vertIndex < shadowVertCount; vertIndex++ )
		vertMap[vertOrder[vertIndex]] = vertIndex;

	for ( triIndex = 0; triIndex < shadowGlob.triCount; triIndex++ )
	{
		tri = &shadowGlob.tris[triIndex];
		partition = &shadowGlob.partitions[tri->partitionId];
		tri->clusterIndex = partition->partitionId;
		tri->firstVertex = partition->firstVert;
		assert( shadowGlob.vertPartition[tri->indices[0]] == tri->partitionId );
		assert( shadowGlob.vertPartition[tri->indices[1]] == tri->partitionId );
		assert( shadowGlob.vertPartition[tri->indices[2]] == tri->partitionId );
		assert( vertMap[tri->indices[0]] >= tri->firstVertex );
		assert( vertMap[tri->indices[1]] >= tri->firstVertex );
		assert( vertMap[tri->indices[2]] >= tri->firstVertex );
		tri->indices[0] = vertMap[tri->indices[0]];
		tri->indices[1] = vertMap[tri->indices[1]];
		tri->indices[2] = vertMap[tri->indices[2]];
	}

	oldVerts = new vec3_t[shadowVertCount];
	memcpy( oldVerts, shadowVerts, sizeof( vec3_t ) * shadowVertCount );
	for ( vertIndex = 0; vertIndex < shadowVertCount; vertIndex++ )
		Vec3Copy( oldVerts[vertIndex], shadowVerts[vertMap[vertIndex]] );
	delete[] vertMap;
	delete[] vertOrder;
	delete[] oldVerts;
	delete[] shadowGlob.partitionsByMaxs;
	delete[] shadowGlob.partitionsByMins;
	delete[] shadowGlob.partitions;
}

static int CompareShadowVertsByPartition( const void *e0, const void *e1 )
{
	int vertex[2] = { *(const int *)e0, *(const int *)e1 };
	int partition0 = shadowGlob.vertPartition[vertex[0]];
	int partition1 = shadowGlob.vertPartition[vertex[1]];
	int id0 = shadowGlob.partitions[partition0].partitionId;
	int id1 = shadowGlob.partitions[partition1].partitionId;

	if ( id0 - id1 )
		return id0 - id1;
	return partition0 - partition1;
#line 877
}

int FloodVertPartition_r( int partitionId, int oldPartitionId, int triCount, int count )
{
	int		triIndex;
	int		matchCount;
	int		vertIndex;

	if ( !oldPartitionId || oldPartitionId == partitionId )
		return count;
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		if ( shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[0]] == oldPartitionId )
			shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[0]] = partitionId;
		if ( shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[1]] == oldPartitionId )
			shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[1]] = partitionId;
		if ( shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[2]] == oldPartitionId )
			shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[2]] = partitionId;
	}
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		matchCount = 0;
		for ( vertIndex = 0; vertIndex < 3; vertIndex++ )
			matchCount += ( shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[vertIndex]] == partitionId );
		if ( !matchCount )
			continue;
		shadowGlob.tris[triIndex].partitionId = partitionId;
		if ( matchCount == 3 )
			continue;
		for ( vertIndex = 0; vertIndex < 3; vertIndex++ )
			count = FloodVertPartition_r( partitionId, shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[vertIndex]], triCount, count );
	}
	return count - 1;
}

static int CompareInts( const void *e0, const void *e1 )
{
	return *(const int *)e0 - *(const int *)e1;
}

static void ShadowTriBounds( const ShadowTri *tri, vec3_t mins, vec3_t maxs )
{
	Vec3Copy( shadowVerts[tri->indices[0]], mins );
	Vec3Copy( shadowVerts[tri->indices[0]], maxs );
	AddPointToBounds( shadowVerts[tri->indices[1]], mins, maxs );
	AddPointToBounds( shadowVerts[tri->indices[2]], mins, maxs );
}

#line 877
static void AddShadowAabbTree( const GenericAabbTreeOptions *options, int firstTri, int nodeCount )
{
	int					baseAabbIndex = shadowGlob.aabbCount;
	int					nodeIndex;

	for ( nodeIndex = 0; nodeIndex < nodeCount; nodeIndex++ )
	{
		ShadowAabb *aabbTree = AllocShadowAabb();
#line 891
		sanityCheck( baseAabbIndex + nodeIndex == shadowGlob.aabbCount - 1 );
		sanityCheck( aabbTree == &shadowGlob.aabbPool[baseAabbIndex + nodeIndex] );
		aabbTree->category = OCC_CASTS_SHARED;
		aabbTree->clusterIndex = shadowGlob.tris[firstTri].clusterIndex;
		aabbTree->firstTri = firstTri + options->nodes[nodeIndex].firstItem;
		aabbTree->triCount = options->nodes[nodeIndex].itemCount;
		sanityCheck( aabbTree->parent == NULL );
		sanityCheck( aabbTree->firstChild == NULL );
		sanityCheck( aabbTree->prevSibling == NULL );
		sanityCheck( aabbTree->nextSibling == NULL );
		ClearBounds( aabbTree->mins, aabbTree->maxs );
		for ( int triIndex = 0; triIndex < aabbTree->triCount; triIndex++ )
		{
			const ShadowTri *tri = &shadowGlob.tris[aabbTree->firstTri + triIndex];
			AddPointToBounds( shadowVerts[tri->indices[0]], aabbTree->mins, aabbTree->maxs );
			AddPointToBounds( shadowVerts[tri->indices[1]], aabbTree->mins, aabbTree->maxs );
			AddPointToBounds( shadowVerts[tri->indices[2]], aabbTree->mins, aabbTree->maxs );
		}
	}

	LinkShadowAabb( NULL, &shadowGlob.aabbPool[baseAabbIndex] );

	for ( nodeIndex = 0; nodeIndex < nodeCount; nodeIndex++ )
	{
		ShadowAabb *aabbTree = &shadowGlob.aabbPool[baseAabbIndex + nodeIndex];
		if ( !options->nodes[nodeIndex].childCount )
		{
			sanityCheck( aabbTree->firstChild == NULL );
			continue;
		}
		aabbTree->firstChild = &shadowGlob.aabbPool[baseAabbIndex + options->nodes[nodeIndex].firstChild];
		for ( int childIndex = 0; childIndex < options->nodes[nodeIndex].childCount; childIndex++ )
		{
			ShadowAabb *child = &shadowGlob.aabbPool[baseAabbIndex + options->nodes[nodeIndex].firstChild + childIndex];
			child->nextSibling = childIndex == options->nodes[nodeIndex].childCount - 1 ? NULL : child + 1;
			child->prevSibling = childIndex == 0 ? NULL : child - 1;
			child->parent = aabbTree;
		}
	}
}

#line 932
static void BuildShadowAabbTrees( void )
{
	GenericAabbTreeOptions	options;

	options.reorderBounds = 0;
	options.mins = new vec3_t[shadowGlob.triCount];
	options.maxs = new vec3_t[shadowGlob.triCount];
	options.nodes = new GenericAabbTree[MAX_MAP_SHADOW_AABBS];
	options.maxNodes = MAX_MAP_SHADOW_AABBS;
	options.minItemsPerLeaf = 16;
	options.maxLeafItems = 32;
	int firstTri = 0;
	while ( firstTri < shadowGlob.triCount )
	{
		ShadowTriBounds( &shadowGlob.tris[firstTri], options.mins[0], options.maxs[0] );
		int partitionId = shadowGlob.tris[firstTri].partitionId;
		int triIndex = firstTri + 1;
		while ( triIndex < shadowGlob.triCount && shadowGlob.tris[triIndex].partitionId == partitionId )
		{
			ShadowTriBounds( &shadowGlob.tris[triIndex], options.mins[triIndex - firstTri], options.maxs[triIndex - firstTri] );
			triIndex++;
		}
		options.items = &shadowGlob.tris[firstTri];
		options.itemCount = triIndex - firstTri;
		options.itemSize = sizeof( ShadowTri );
		AddShadowAabbTree( &options, firstTri, BuildAabbTree( &options ) );
		firstTri = triIndex;
	}
	delete[] options.mins;
	delete[] options.maxs;
	delete[] options.nodes;
}

#line 968
#line 979
static ShadowAabb *FindSmallestContainer_r( const ShadowAabb *aabb, ShadowAabb *list, ShadowAabb *best, float *volumeMin )
{

#line 986
	assert( aabb );
	assert( volumeMin );
	for ( ShadowAabb *container = list; container; container = container->nextSibling )
	{
		if ( container == aabb
			|| container->category == OCC_CASTS_UNIQUE
			|| container->mins[0] > aabb->mins[0]
			|| container->mins[1] > aabb->mins[1]
			|| container->mins[2] > aabb->mins[2]
			|| container->maxs[0] < aabb->maxs[0]
			|| container->maxs[1] < aabb->maxs[1]
			|| container->maxs[2] < aabb->maxs[2] )
			continue;

		vec3_t size;
		Vec3Sub( container->maxs, container->mins, size );
		float volume = size[0] * size[1] * size[2];
		if ( volume > *volumeMin )
			continue;

		*volumeMin = volume;
		ShadowAabb *aabbChosen = FindSmallestContainer_r( aabb, container->firstChild, container, volumeMin );
#line 1013
		sanityCheck( aabbChosen );
		if ( 3 * ( aabb->triCount + aabbChosen->triCount ) < 0x7FC0 )
			best = aabbChosen;
	}
	return best;
}

static ShadowAabb *FindSmallestContainer( const ShadowAabb *aabb )
{
	float	volumeMin = FLT_MAX;

	return FindSmallestContainer_r( aabb, shadowGlob.aabbList, NULL, &volumeMin );
}

#line 1028
#line 1032
static void NestShadowAabbs( void )
{
	ShadowAabb	*next;

	for ( ShadowAabb *aabb = shadowGlob.aabbPool; aabb; aabb = next )
	{
		next = aabb->nextSibling;
		if ( aabb->category == OCC_CASTS_UNIQUE )
			continue;
		ShadowAabb *aabbContainer = FindSmallestContainer( aabb );
		if ( !aabbContainer )
			continue;
#line 1046
		sanityCheck( aabb != aabbContainer );
		UnlinkShadowAabb( aabb );
		LinkShadowAabb( aabbContainer, aabb );
	}
}

#line 1052
void BuildShadowAabbs( void )
{
	BuildShadowAabbTrees();
	NestShadowAabbs();
}

#line 799
static void BuildShadowPartitions( void )
{
	int			partitionCount;
	int			uniquePartitionCount;
	int			triIndex;
	int			chosenPartition;
	int			vertIndex;
	int			vertPartitions[3];
	int			oldPartitionId;

	if ( !shadowVertCount )
		return;

	sanityCheck( shadowGlob.vertPartition == NULL );
	shadowGlob.vertPartition = new int[shadowVertCount];
	memset( shadowGlob.vertPartition, 0, sizeof( int ) * shadowVertCount );

	partitionCount = 1;
	uniquePartitionCount = 1;
	shadowGlob.tris[0].partitionId = 1;
	shadowGlob.vertPartition[shadowGlob.tris[0].indices[0]] = 1;
	shadowGlob.vertPartition[shadowGlob.tris[0].indices[1]] = 1;
	shadowGlob.vertPartition[shadowGlob.tris[0].indices[2]] = 1;

	for ( triIndex = 1; triIndex < shadowGlob.triCount; triIndex++ )
	{
		vertPartitions[0] = shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[0]];
		vertPartitions[1] = shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[1]];
		vertPartitions[2] = shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[2]];
		if ( vertPartitions[0] == vertPartitions[1] && vertPartitions[1] == vertPartitions[2] )
		{
			if ( vertPartitions[0] )
			{
				chosenPartition = vertPartitions[0];
			}
			else
			{
				chosenPartition = ++partitionCount;
				uniquePartitionCount++;
			}
		}
		else
		{
			chosenPartition = I_max( vertPartitions[0], I_max( vertPartitions[1], vertPartitions[2] ) );
			sanityCheck( chosenPartition );
			for ( vertIndex = 0; vertIndex < 3; vertIndex++ )
			{
				oldPartitionId = shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[vertIndex]];
				uniquePartitionCount = FloodVertPartition_r( chosenPartition, oldPartitionId, triIndex, uniquePartitionCount );
			}
		}
		shadowGlob.tris[triIndex].partitionId = chosenPartition;
		shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[0]] = chosenPartition;
		shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[1]] = chosenPartition;
		shadowGlob.vertPartition[shadowGlob.tris[triIndex].indices[2]] = chosenPartition;
	}

	ClusterShadowVerts( partitionCount + 1 );
	delete[] shadowGlob.vertPartition;
	shadowGlob.vertPartition = NULL;

	sanityCheck( uniquePartitionCount > 0 );
	if ( uniquePartitionCount != 1 )
		qsort( shadowGlob.tris, shadowGlob.triCount, sizeof( ShadowTri ), CompareInts );
}

static void AddShadowTriIfFacing( const vec4_t lightPlane, const vec3_t xyz[3] )
{
	vec4_t	plane;

	if ( !ShadowPlaneFromPoints( plane, xyz[0], xyz[1], xyz[2] ) )
		return;
	if ( Vec4Dot( plane, lightPlane ) > 0 )
		return;
	AddShadowTri( xyz );
}

static bool ShadowTriInAabbList( const ShadowAabb *aabb, int triIndex )
{
	for ( ; aabb; aabb = aabb->nextSibling )
	{
		if ( triIndex - aabb->firstTri >= 0 && triIndex - aabb->firstTri < aabb->triCount )
			return true;
	}
	return false;
}

#line 1075
static void EmitSharedShadowIndices_r( const ShadowAabb *bspAabb, dshadowAabbTree_t *diskAabb )
{
	int					triIndex;
	const ShadowTri		*tri;
	const ShadowAabb	*child;
	dshadowAabbTree_t	*diskChild;

	assert( bspAabb );
	assertWithInt( bspAabb->category == OCC_CASTS_SHARED, bspAabb->category );
	diskAabb->u.shared.shadowIndex = shadowIndexCount;
	if ( shadowIndexCount + 3 * bspAabb->triCount > MAX_MAP_SHADOW_INDICES )
		Error( "MAX_MAP_SHADOW_INDICES (%i) exceeded\n", MAX_MAP_SHADOW_INDICES );
	for ( triIndex = bspAabb->firstTri; triIndex < bspAabb->firstTri + bspAabb->triCount; triIndex++ )
	{
		if ( ShadowTriInAabbList( bspAabb->firstChild, triIndex ) )
			continue;
		tri = &shadowGlob.tris[triIndex];
		shadowIndices[shadowIndexCount + 0] = tri->indices[0] - tri->firstVertex;
		shadowIndices[shadowIndexCount + 1] = tri->indices[1] - tri->firstVertex;
		shadowIndices[shadowIndexCount + 2] = tri->indices[2] - tri->firstVertex;
		shadowIndexCount += 3;
	}
	if ( bspAabb->firstChild )
	{
		diskChild = &shadowAabbTrees[diskAabb->firstChildIndex];
		for ( child = bspAabb->firstChild; child; child = child->nextSibling, diskChild++ )
			if ( child->category == OCC_CASTS_SHARED )
				EmitSharedShadowIndices_r( child, diskChild );
	}
	diskAabb->u.shared.shadowIndexCount = shadowIndexCount - diskAabb->u.shared.shadowIndex;
	assert( diskAabb->u.shared.shadowIndexCount );
}

static void EmitSharedShadowIndices( const ShadowAabb *list, dshadowAabbTree_t *diskAabb )
{
	for ( ; list; list = list->nextSibling, diskAabb++ )
	{
		if ( list->category == OCC_CASTS_SHARED )
			EmitSharedShadowIndices_r( list, diskAabb );
	}
}

#line 1121
static dshadowAabbTree_t *EmitShadowAabb( const ShadowAabb *aabb )
{
	dshadowAabbTree_t	*diskAabb;

	assert( aabb );
	assert( shadowAabbCount < MAX_MAP_SHADOW_AABBS );
	diskAabb = &shadowAabbTrees[shadowAabbCount++];
	diskAabb->materialIndex = aabb->clusterIndex;
	if ( aabb->category == OCC_CASTS_UNIQUE )
	{
		diskAabb->isLeaf = 1;
		diskAabb->u.triSoupIndex = aabb->firstTri;
	}
	else
	{
		diskAabb->isLeaf = 0;
	}
	Vec3Copy( aabb->mins, diskAabb->mins );
	Vec3Copy( aabb->maxs, diskAabb->maxs );
	return diskAabb;
}

static unsigned short EmitShadowAabbs_r( const ShadowAabb *list )
{
	const ShadowAabb	*aabb;
	int					firstIndex;
	int					diskIndex;

	firstIndex = shadowAabbCount;
	for ( aabb = list; aabb; aabb = aabb->nextSibling )
		EmitShadowAabb( aabb );
	for ( aabb = list, diskIndex = firstIndex; aabb; aabb = aabb->nextSibling, diskIndex++ )
	{
		shadowAabbTrees[diskIndex].firstChildIndex = shadowAabbCount;
		shadowAabbTrees[diskIndex].childCount = EmitShadowAabbs_r( aabb->firstChild );
	}
	return diskIndex - firstIndex;
}

int EmitShadowAabbTrees( void )
{
	dshadowAabbTree_t	*firstDiskAabb;
	int					aabbCount;

	firstDiskAabb = &shadowAabbTrees[shadowAabbCount];
	aabbCount = EmitShadowAabbs_r( shadowGlob.aabbList );
	EmitSharedShadowIndices( shadowGlob.aabbList, firstDiskAabb );
	return aabbCount;
}

void InitShadowGlob( void )
{
	shadowGlob.materialCategory = new int[MAX_MAP_MATERIALS];
	memset( shadowGlob.materialCategory, 0, sizeof( int ) * MAX_MAP_MATERIALS );
	shadowGlob.shadowcasterSortKey = ShaderInfoForShader( "shadowcaster" )->sortKey;
	shadowGlob.tris = new ShadowTri[MAX_SHADOW_TRIS];
	shadowGlob.aabbPool = new ShadowAabb[MAX_MAP_SHADOW_AABBS];
	shadowGlob.aabbList = NULL;
	shadowGlob.aabbCount = 0;
	shadowGlob.vertHash = new int[SHADOW_VERT_HASH_SIZE];
	memset( shadowGlob.vertHash, 0xFF, sizeof( int ) * SHADOW_VERT_HASH_SIZE );
}

void ShutdownShadowGlob( void )
{
	delete[] shadowGlob.materialCategory;
	delete[] shadowGlob.tris;
	delete[] shadowGlob.aabbPool;
	delete[] shadowGlob.vertHash;
}

static void CollectShadowTris( const vec4_t lightPlane, qboolean debug )
{
	int					soupIndex;
	ShadowExtraTri		*tri;

	for ( soupIndex = 0; soupIndex < numTriangleSurfaces; soupIndex++ )
		AddTriangleSoupShadowTris( soupIndex, lightPlane );
	for ( tri = shadowGlob.extraTris; tri; tri = tri->next )
		AddShadowTriIfFacing( lightPlane, tri->xyz );
}

static int BuildShadowCluster( const dlight_t *light, qboolean debug )
{
	vec4_t				lightPlane;
	int					firstAabbIndex;
	dshadowAabbTree_t	*firstDiskAabb;
	int					aabbCount;

	dlights[numLights++] = *light;
	if ( light->type == 1 )
	{
		Vec3Copy( light->dir, lightPlane );
		lightPlane[3] = 0;
	}
	else
	{
		Vec3Copy( light->origin, lightPlane );
		lightPlane[3] = 1.0f;
	}
	CollectShadowTris( lightPlane, debug );
	printf( "building AABBs for shadow tris...\n" );
	BuildShadowPartitions();
	BuildShadowAabbs();
	firstAabbIndex = shadowAabbCount;
	firstDiskAabb = &shadowAabbTrees[shadowAabbCount];
	aabbCount = EmitShadowAabbs_r( shadowGlob.aabbList );
	EmitSharedShadowIndices( shadowGlob.aabbList, firstDiskAabb );
	return EmitShadowSource( firstAabbIndex, aabbCount );
}

#line 1245
void BuildShadows( qboolean debug )
{
	dlight_t	light;
	vec3_t		angles;

	printf( "\nFinding shadow casters...\n" );
	assert( entity_num == 0 );
	InitShadowGlob();
	memset( &light, 0, sizeof( light ) );
	light.type = 1;
	GetVectorForKey( &entities[0], "suncolor", light.color );
	if ( !Vec3Compare( light.color, vec3_origin ) )
	{
		GetVectorForKey( &entities[0], "sundirection", angles );
		AngleVectors( angles, light.dir, NULL, NULL );
		BuildShadowCluster( &light, debug );
	}
	ShutdownShadowGlob();
}

#line 1269
int ShaderCastsShadow( const shaderInfo_t *si )
{
	assertMsg( si->surfaceFlags & SURF_NODRAW, si->shader );
	return ( si->surfaceFlags & SURF_NOCASTSHADOW ) == 0;
}

#line 1285
void AddShadowCasterTri( int usage, const vec3_t v0, const vec3_t v1, const vec3_t v2 )
{
	ShadowExtraTri	*tri;

	assert( usage != SHADOWTRI_USE_NEVER );
	tri = new ShadowExtraTri;
	if ( !tri )
		Error( "Out of memory" );
	tri->next = shadowGlob.extraTris;
	shadowGlob.extraTris = tri;
	tri->usage = usage;
	Vec3Copy( v0, tri->xyz[0] );
	Vec3Copy( v1, tri->xyz[1] );
	Vec3Copy( v2, tri->xyz[2] );
}

static int ShadowVertHash( const vec3_t xyz )
{
	return ( 40499 * FastRound( xyz[0] ) + 25031 * FastRound( xyz[1] ) + 15473 * FastRound( xyz[2] ) ) & ( SHADOW_VERT_HASH_SIZE - 1 );
}

static int FindOrAddShadowVert( const vec3_t xyz )
{
	int		hash;
	int		vertIndex;

	hash = ShadowVertHash( xyz );
	for ( vertIndex = shadowGlob.vertHash[hash]; vertIndex >= 0; vertIndex = shadowGlob.vertHash[hash] )
	{
		if ( Vec3Compare( xyz, shadowVerts[vertIndex] ) )
			return vertIndex;
		hash = ( hash + 1 ) & ( SHADOW_VERT_HASH_SIZE - 1 );
	}
	if ( shadowVertCount == MAX_MAP_SHADOW_VERTS )
		Error( "MAX_MAP_SHADOW_VERTS (%i) exceeded\n", MAX_MAP_SHADOW_VERTS );
	vertIndex = shadowVertCount++;
	shadowGlob.vertHash[hash] = vertIndex;
	Vec3Copy( xyz, shadowVerts[vertIndex] );
	return vertIndex;
}

void AddShadowTri( const vec3_t xyz[3] )
{
	if ( 3 * shadowGlob.triCount > MAX_MAP_SHADOW_INDICES )
		Error( "MAX_MAP_SHADOW_INDICES (%i) exceeded\n", MAX_MAP_SHADOW_INDICES );
	shadowGlob.tris[shadowGlob.triCount].indices[0] = FindOrAddShadowVert( xyz[0] );
	shadowGlob.tris[shadowGlob.triCount].indices[1] = FindOrAddShadowVert( xyz[1] );
	shadowGlob.tris[shadowGlob.triCount].indices[2] = FindOrAddShadowVert( xyz[2] );
	shadowGlob.triCount++;
}
