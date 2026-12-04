#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"

// collision.cpp: curve and terrain collision (triangles, edges, borders, partitions and the per-leaf AABB lists).
// Type, field and function names are GUESSED unless an assert text names them.

#define	MAX_COLLISION_TRIS			0x40000
#define	MAX_COLLISION_VERTS			0x40000
#define	MAX_COLLISION_EDGES			0x80000
#define	MAX_COLLISION_PARTITIONS	0x20000
#define	COLLISION_EDGE_HASH_SIZE	1024

enum
{
	SUBDIVIDE_FAILURE_ALLOWED,
	SUBDIVIDE_FAILURE_FORCE_SPLIT
};

struct CollisionVert
{
	int		useCount;
	int		partitionId;
	vec3_t	xyz;
	int		diskIndex;
};

struct CollisionEdge
{
	int		useCount;
	int		isInterior;
	int		isBorder;
	int		contents;
	float	normalZ;
	int		vertIndex[2];
	int		oppositeVert;
	vec3_t	origin;
	vec3_t	axis[3];
	float	length;
	int		diskIndex;
	CollisionEdge	*hashNext;
};

struct CollisionPartitionSplit
{
	float	sideMins[2];
	float	sideMaxs[2];
	int		sideCount[2];
	int		unusedCount;
};

static struct
{
	bool			initialized;
	int				firstTri;
	int				maxTris;
	int				triCount;
	collisionTri_t	*tris;
	int				firstVert;
	int				maxVerts;
	int				vertCount;
	CollisionVert	*verts;
	int				firstEdge;
	int				maxEdges;
	int				edgeCount;
	int				interiorEdgeCount;
	CollisionEdge	*edges;
	CollisionEdge	*edgeHash[COLLISION_EDGE_HASH_SIZE];
	int				firstPartition;
	int				maxPartitions;
	int				partitionCount;
	collisionPartition_t	*partitions;
	int				minPartitionTris;
	vec3_t			maxPartitionSize;
	float			maxPartitionSplitRatio;
	int				edgeUseCount;
} collGlob;

void CollVec_ComputeTrianglePlanes( const float *p0, const float *p1, const float *p2, const float *normal, float *plane1, float *plane2 );

static collisionTri_t *AllocCollisionTri( void )
{
	if ( collGlob.triCount == collGlob.maxTris )
		Error( "max collision triangles (%i) exceeded\n", collGlob.maxTris );
	collGlob.triCount++;
	return &collGlob.tris[collGlob.triCount - 1];
}

static int CollisionEdgeHash( int vertIndex0, int vertIndex1 )
{
	return ( ( vertIndex0 - 407 ) * ( vertIndex1 - 407 ) ) & ( COLLISION_EDGE_HASH_SIZE - 1 );
}

static void TriArrayBounds( const collisionTri_t *triArray, int triCount, vec3_t mins, vec3_t maxs );

static void FinishTriPartition( collisionTri_t *triArray, int triCount )
{
	collisionPartition_t	*partition;

	partition = &collGlob.partitions[triArray->partitionId - 1];
	partition->tris = triArray;
	partition->triCount = triCount;
	TriArrayBounds( triArray, triCount, partition->mins, partition->maxs );
	partition->index = partition - collGlob.partitions;
}

static int AddCollisionVert( const vec3_t xyz )
{
	int				vertIndex;
	CollisionVert	*vert;

	vert = &collGlob.verts[collGlob.firstVert];
	for ( vertIndex = collGlob.firstVert; vertIndex < collGlob.vertCount; vertIndex++, vert++ )
	{
		if ( Vec3Compare( xyz, vert->xyz ) )
		{
			vert->useCount++;
			return vertIndex;
		}
	}
	if ( collGlob.vertCount == collGlob.maxVerts )
		Error( "max collision vertices (%i) exceeded\n", collGlob.maxVerts );
	collGlob.vertCount++;
	vert->useCount = 1;
	vert->partitionId = 0;
	Vec3Copy( xyz, vert->xyz );
	return vertIndex;
}

static bool IsEdgeInterior( int contents, CollisionEdge *edge, const vec4_t plane )
{
	float	dist;
	float	distSq[2];
	float	maxDistSq;

	if ( edge->contents != contents )
	{
		edge->contents = 0;
		edge->isBorder = qtrue;
		return false;
	}
	if ( edge->isBorder )
		return false;
	dist = Vec3Dot( plane, collGlob.verts[edge->oppositeVert].xyz ) - plane[3];
	if ( dist <= 0 )
		return false;
	distSq[0] = Vec3DistanceSq( collGlob.verts[edge->vertIndex[0]].xyz, collGlob.verts[edge->oppositeVert].xyz );
	distSq[1] = Vec3DistanceSq( collGlob.verts[edge->vertIndex[1]].xyz, collGlob.verts[edge->oppositeVert].xyz );
	maxDistSq = I_fmax( distSq[0], distSq[1] );
	if ( dist * dist < maxDistSq * 0.0000000064f )
		return false;
	return true;
}

#line 179
static int AddCollisionEdge( int vertIndex0, int vertIndex1, int oppositeVert, int contents, const vec4_t plane )
{
	int				hash;
	CollisionEdge	*edge;

	hash = CollisionEdgeHash( vertIndex0, vertIndex1 );
	for ( edge = collGlob.edgeHash[hash]; edge; edge = edge->hashNext )
	{
		bool reversed = vertIndex0 == edge->vertIndex[1] && vertIndex1 == edge->vertIndex[0];
		bool same = vertIndex0 == edge->vertIndex[0] && vertIndex1 == edge->vertIndex[1];
		if ( same || reversed )
		{
			edge->useCount++;
			if ( edge->useCount == 2 )
			{
				edge->isInterior = IsEdgeInterior( contents, edge, plane );
				if ( edge->isInterior )
				{
					collGlob.interiorEdgeCount++;
				}
				else
				{
					if ( !edge->isBorder && edge->normalZ * plane[2] <= 0 && plane[2] != edge->normalZ )
						edge->isBorder = qtrue;
					if ( edge->isBorder && edge->normalZ * edge->normalZ < plane[2] * plane[2] )
					{
						edge->oppositeVert = oppositeVert;
						collGlob.edgeUseCount++;
						return edge - collGlob.edges;
					}
				}
			}
			else
			{
#line 215
				sanityCheck( edge->useCount >= 3 );
				if ( edge->isInterior )
					collGlob.interiorEdgeCount--;
				edge->isInterior = qfalse;
				edge->isBorder = qtrue;
			}
			collGlob.edgeUseCount++;
			return edge - collGlob.edges;
		}
	}

	if ( collGlob.edgeCount == collGlob.maxEdges )
		Error( "max collision edges (%i) exceeded\n", collGlob.maxEdges );
	edge = &collGlob.edges[collGlob.edgeCount++];
	edge->hashNext = collGlob.edgeHash[hash];
	collGlob.edgeHash[hash] = edge;
	edge->contents = contents;
	edge->useCount = 1;
	edge->isBorder = qfalse;
	edge->isInterior = qfalse;
	edge->normalZ = plane[2];
	edge->oppositeVert = oppositeVert;
	edge->vertIndex[0] = vertIndex0;
	edge->vertIndex[1] = vertIndex1;
	Vec3Copy( collGlob.verts[vertIndex0].xyz, edge->origin );
	Vec3Sub( collGlob.verts[vertIndex1].xyz, collGlob.verts[vertIndex0].xyz, edge->axis[2] );
	edge->length = Vec3Normalize( edge->axis[2] );
	PerpendicularVector( edge->axis[2], edge->axis[0] );
	Vec3Cross( edge->axis[2], edge->axis[0], edge->axis[1] );
	return edge - collGlob.edges;
#line 245
}

#line 259
static void AddCollisionTri( const vec3_t v0, const vec3_t v1, const vec3_t v2, mapDrawSurface_t *ds )
{
	vec4_t			plane;
	collisionTri_t	*tri;

	if ( !ds->contents )
		return;
	if ( !PlaneFromPoints( plane, v0, v1, v2 ) )
		return;
	tri = AllocCollisionTri();
	Vec3Copy( v0, tri->mins );
	Vec3Copy( v0, tri->maxs );
	AddPointToBounds( v1, tri->mins, tri->maxs );
	AddPointToBounds( v2, tri->mins, tri->maxs );
	tri->ds = ds;
	tri->partitionId = 0;
	Vec4Copy( plane, tri->plane );
	CollVec_ComputeTrianglePlanes( v0, v1, v2, plane, tri->svec, tri->tvec );
	tri->vertIndices[0] = AddCollisionVert( v0 );
	tri->vertIndices[1] = AddCollisionVert( v1 );
	tri->vertIndices[2] = AddCollisionVert( v2 );
	assert( Vec3Compare( collGlob.verts[tri->vertIndices[0]].xyz, v0 ) );
	assert( Vec3Compare( collGlob.verts[tri->vertIndices[1]].xyz, v1 ) );
	assert( Vec3Compare( collGlob.verts[tri->vertIndices[2]].xyz, v2 ) );
	tri->edgeIndices[0] = AddCollisionEdge( tri->vertIndices[1], tri->vertIndices[2], tri->vertIndices[0], tri->ds->contents, plane );
	tri->edgeIndices[1] = AddCollisionEdge( tri->vertIndices[2], tri->vertIndices[0], tri->vertIndices[1], tri->ds->contents, plane );
	tri->edgeIndices[2] = AddCollisionEdge( tri->vertIndices[0], tri->vertIndices[1], tri->vertIndices[2], tri->ds->contents, plane );
}

static void AddPatchCollision( mapDrawSurface_t *ds )
{
	mesh_t	mesh;
	mesh_t	*subdivided;
	mesh_t	*trimmed;
	int		x, y;
	int		i0, i1, i2, i3;

	mesh.width = ds->patchWidth;
	mesh.height = ds->patchHeight;
	mesh.verts = ds->verts;
	subdivided = SubdivideMesh( mesh, (float)ds->patchSubdivisions, 999.0f, NULL, NULL );
	PutMeshOnCurve( *subdivided );
	trimmed = RemoveLinearMeshColumnsRows( subdivided, NULL, NULL );
	FreeMesh( subdivided );
	for ( x = 0; x < trimmed->width - 1; x++ )
	{
		for ( y = 0; y < trimmed->height - 1; y++ )
		{
			i0 = x + y * trimmed->width;
			i1 = i0 + 1;
			i2 = i0 + trimmed->width;
			i3 = i2 + 1;
			AddCollisionTri( trimmed->verts[i2].xyz, trimmed->verts[i3].xyz, trimmed->verts[i1].xyz, ds );
			AddCollisionTri( trimmed->verts[i1].xyz, trimmed->verts[i0].xyz, trimmed->verts[i2].xyz, ds );
		}
	}
	FreeMesh( trimmed );
}

static void AddTriangleSoupCollision( mapDrawSurface_t *ds )
{
	int		i;

	for ( i = 0; i < ds->indexCount; i += 3 )
		AddCollisionTri( ds->verts[ds->indexes[i]].xyz, ds->verts[ds->indexes[i + 1]].xyz, ds->verts[ds->indexes[i + 2]].xyz, ds );
}

#line 352
static void AddCollisionSurfaces( entity_t *entity )
{
	int					i;
	mapDrawSurface_t	*ds;
	int					edgeIndex;
	CollisionEdge		*edge;

	for ( i = entity->firstDrawSurf; i < numMapDrawSurfs; i++ )
	{
		ds = &mapDrawSurfs[i];
		if ( !ds->vertCount || ( ds->contents & CONTENTS_NONCOLLIDING ) )
			continue;
		if ( ds->patch )
			AddPatchCollision( ds );
		else if ( ds->triangleSoup )
			AddTriangleSoupCollision( ds );
	}

	for ( edgeIndex = collGlob.firstEdge; edgeIndex < collGlob.edgeCount; edgeIndex++ )
	{
		edge = &collGlob.edges[edgeIndex];
		if ( !edge->isInterior )
			continue;
		assert( collGlob.verts[edge->vertIndex[0]].useCount > 0 );
		assert( collGlob.verts[edge->vertIndex[1]].useCount > 0 );
		collGlob.verts[edge->vertIndex[0]].useCount--;
		collGlob.verts[edge->vertIndex[1]].useCount--;
	}
}

#line 384
static void AssignTriPartitionIds( void )
{
	int				triIndex;
	int				firstFreeTri;
	int				partitionId;
	bool			grew;
	collisionTri_t	*tri;
	CollisionVert	*verts[3];

	firstFreeTri = collGlob.firstTri;
	partitionId = collGlob.partitionCount + 1;
	for ( ;; )
	{
		tri = &collGlob.tris[firstFreeTri];
		verts[0] = &collGlob.verts[tri->vertIndices[0]];
		verts[1] = &collGlob.verts[tri->vertIndices[1]];
		verts[2] = &collGlob.verts[tri->vertIndices[2]];
		sanityCheck( verts[0]->partitionId == 0 );
		sanityCheck( verts[1]->partitionId == 0 );
		sanityCheck( verts[2]->partitionId == 0 );

		verts[0]->partitionId = partitionId;
		verts[1]->partitionId = partitionId;
		verts[2]->partitionId = partitionId;

		do
		{
			grew = false;
			triIndex = firstFreeTri;
			firstFreeTri = -1;

			sanityCheck( collGlob.tris[triIndex].partitionId == 0 );
			tri = &collGlob.tris[triIndex];
			for ( ; triIndex < collGlob.triCount; triIndex++, tri++ )
			{
				if ( tri->partitionId )
					continue;
				verts[0] = &collGlob.verts[tri->vertIndices[0]];
				verts[1] = &collGlob.verts[tri->vertIndices[1]];
				verts[2] = &collGlob.verts[tri->vertIndices[2]];
				sanityCheck( verts[0]->partitionId == 0 || verts[0]->partitionId == partitionId );
				sanityCheck( verts[1]->partitionId == 0 || verts[1]->partitionId == partitionId );
				sanityCheck( verts[2]->partitionId == 0 || verts[2]->partitionId == partitionId );
				if ( verts[0]->partitionId || verts[1]->partitionId || verts[2]->partitionId )
				{
					if ( !verts[0]->partitionId )
					{
						verts[0]->partitionId = partitionId;
						grew = true;
					}
					if ( !verts[1]->partitionId )
					{
						verts[1]->partitionId = partitionId;
						grew = true;
					}
					if ( !verts[2]->partitionId )
					{
						verts[2]->partitionId = partitionId;
						grew = true;
					}
					tri->partitionId = partitionId;
				}
				else if ( firstFreeTri < 0 )
				{
					firstFreeTri = triIndex;
				}
			}
			if ( firstFreeTri < 0 )
			{
				collGlob.partitionCount = partitionId;
				return;
			}
		}
		while ( grew );
		partitionId++;
	}
}

#line 462
static int CompareTrisByMaterial( const void *e0, const void *e1 )
{
	const collisionTri_t	*tri0;
	const collisionTri_t	*tri1;
	int						diff;

	tri0 = (const collisionTri_t *)e0;
	tri1 = (const collisionTri_t *)e1;
	assert( tri0->ds );
	assert( tri1->ds );
	diff = tri0->ds->contents - tri1->ds->contents;
	if ( diff )
		return diff;

	assert( tri0->ds->mtlTex );
	assert( tri1->ds->mtlTex );
	return tri0->ds->mtlTex->surfaceFlags - tri1->ds->mtlTex->surfaceFlags;
}

#line 486
static void SortTrisByMaterial( collisionTri_t *triArray, int triCount )
{
	int		triIndex;
	int		partitionId;

	assert( triArray );
	assert( triCount );
	qsort( triArray, triCount, sizeof( collisionTri_t ), CompareTrisByMaterial );
	partitionId = triArray[0].partitionId;
	for ( triIndex = 0; triIndex < triCount - 1; triIndex++ )
	{
		if ( triArray[triIndex].ds->contents != triArray[triIndex + 1].ds->contents
			|| triArray[triIndex].ds->mtlTex->surfaceFlags != triArray[triIndex + 1].ds->mtlTex->surfaceFlags )
			partitionId = ++collGlob.partitionCount;
		triArray[triIndex + 1].partitionId = partitionId;
	}
}

static void SwapCollisionTris( collisionTri_t *tri0, collisionTri_t *tri1 )
{
	collisionTri_t	temp;

	if ( tri0 == tri1 )
		return;
	temp = *tri0;
	*tri0 = *tri1;
	*tri1 = temp;
}

static void TriArrayBounds( const collisionTri_t *triArray, int triCount, vec3_t mins, vec3_t maxs )
{
	int		triIndex;

	Vec3Copy( triArray[0].mins, mins );
	Vec3Copy( triArray[0].maxs, maxs );
	for ( triIndex = 1; triIndex < triCount; triIndex++ )
		ExpandBounds( triArray[triIndex].mins, triArray[triIndex].maxs, mins, maxs );
}

#line 538
static void AssignTriToPartitionSide( CollisionPartitionSplit *partition, int axis, collisionTri_t *tri, int sideIndex, collisionTri_t *triArray )
{
	assert( tri );
	assert( triArray );
	assert( axis >= 0 && axis < 3 );
	assert( partition );
	assert( partition->unusedCount > 0 );

	if ( partition->sideMins[sideIndex] > tri->mins[axis] )
		partition->sideMins[sideIndex] = tri->mins[axis];
	if ( partition->sideMaxs[sideIndex] < tri->maxs[axis] )
		partition->sideMaxs[sideIndex] = tri->maxs[axis];

	assert( sideIndex == 0 || sideIndex == 1 );
	SwapCollisionTris( &triArray[partition->sideCount[0] + sideIndex * ( partition->unusedCount - 1 )], tri );
	partition->unusedCount--;
	partition->sideCount[sideIndex]++;
}

#line 566
static int SubdivideTriArray( collisionTri_t *triArray, int triCount, int axis, int failureMode )
{
	CollisionPartitionSplit	partition =
	{
		{ MAX_WORLD_COORD, MAX_WORLD_COORD },
		{ MIN_WORLD_COORD, MIN_WORLD_COORD },
		{ 0, 0 },
		triCount
	};
	collisionTri_t	*tri;
	collisionTri_t	*best;
	int				triIndex;

	while ( partition.unusedCount )
	{
		best = &triArray[partition.sideCount[0]];
		if ( partition.sideCount[0] > partition.sideCount[1] || partition.sideMaxs[0] - partition.sideMins[0] > partition.sideMaxs[1] - partition.sideMins[1] )
		{
			tri = &triArray[partition.sideCount[0] + 1];
			for ( triIndex = 1; triIndex < partition.unusedCount; triIndex++, tri++ )
			{
				if ( best->mins[axis] < tri->mins[axis] )
					best = tri;
			}
			AssignTriToPartitionSide( &partition, axis, best, 1, triArray );
			triIndex = 0;
			tri = &triArray[partition.sideCount[0] + partition.unusedCount - 1];
			if ( partition.unusedCount > 0 )
			{
				do
				{
#line 595
					sanityCheck( partition.sideMins[1] >= tri->mins[axis] );
					if ( partition.sideMins[1] == tri->mins[axis] )
						AssignTriToPartitionSide( &partition, axis, tri, 1, triArray );
					else
						triIndex++;
					tri--;
#line 601
					sanityCheck( tri == &triArray[partition.sideCount[0] + partition.unusedCount - 1 - triIndex] );
				} while ( triIndex < partition.unusedCount );
			}
		}

		else
		{
			tri = best + 1;
			for ( triIndex = 1; triIndex < partition.unusedCount; triIndex++, tri++ )
			{
				if ( best->maxs[axis] > tri->maxs[axis] )
					best = tri;
			}
			AssignTriToPartitionSide( &partition, axis, best, 0, triArray );
			tri = &triArray[partition.sideCount[0]];
			for ( triIndex = 0; triIndex < partition.unusedCount; )
			{
#line 617
				sanityCheck( partition.sideMaxs[0] <= tri->maxs[axis] );
				if ( partition.sideMaxs[0] == tri->maxs[axis] )
					AssignTriToPartitionSide( &partition, axis, tri, 0, triArray );
				else
					triIndex++;
				tri++;
#line 623
				sanityCheck( tri == &triArray[partition.sideCount[0] + triIndex] );
			}
		}
	}

	if ( failureMode == SUBDIVIDE_FAILURE_FORCE_SPLIT )
	{
		if ( !partition.sideCount[0] || !partition.sideCount[1] )
		{
			partition.sideCount[0] = triCount / 2;
		}

	}
	else
	{
#line 638
		assert( failureMode == SUBDIVIDE_FAILURE_ALLOWED );
		if ( !partition.sideCount[0] || !partition.sideCount[1] )
			return 0;
		if ( partition.sideMaxs[0] - partition.sideMins[1] > 0
			&& partition.sideMaxs[0] - partition.sideMins[1] > ( partition.sideMaxs[1] - partition.sideMins[0] ) * collGlob.maxPartitionSplitRatio )
			return 0;
	}

	collGlob.partitionCount++;
	for ( triIndex = 0, tri = triArray; triIndex < partition.sideCount[0]; triIndex++, tri++ )
		tri->partitionId = collGlob.partitionCount;
	return partition.sideCount[0];
#line 650
}

static void GetAxisOrder( const vec3_t size, int order[3] )
{
	order[0] = 0;
	order[1] = 1;
	order[2] = 2;
	if ( size[1] > size[0] )
	{
		order[1] = 0;
		order[0] = 1;
	}
	if ( size[2] > size[order[0]] )
	{
		order[2] = order[1];
		order[1] = order[0];
		order[0] = 2;
	}
	else if ( size[2] > size[order[1]] )
	{
		order[2] = order[1];
		order[1] = 2;
	}
}

static void ForEachTriPartition( void (*callback)( collisionTri_t *triArray, int triCount ) )
{
	int				triIndex;
	int				nextTriIndex;
	collisionTri_t	*tri;

	for ( triIndex = collGlob.firstTri; triIndex < collGlob.triCount; triIndex = nextTriIndex )
	{
		tri = &collGlob.tris[triIndex];
		nextTriIndex = triIndex + 1;
		while ( nextTriIndex < collGlob.triCount && tri->partitionId == collGlob.tris[nextTriIndex].partitionId )
			nextTriIndex++;
		callback( tri, nextTriIndex - triIndex );
	}
}

static int CompareTrisByPartitionId( const void *e0, const void *e1 )
{
	return ((const collisionTri_t *)e0)->partitionId - ((const collisionTri_t *)e1)->partitionId;
}

static void SortTrisByPartitionId( void )
{
	qsort( &collGlob.tris[collGlob.firstTri], collGlob.triCount - collGlob.firstTri, sizeof( collisionTri_t ), CompareTrisByPartitionId );
}

#line 791
static int FilterPartitionWindingIntoTree_r( winding_t *w, int partitionIndex, node_t *node )
{
	winding_t		*front, *back;
	plane_t			*plane;
	drawSurfRef_t	*ref;
	int				count;

	assert( w );
	if ( node->planenum != PLANENUM_LEAF )
	{
		plane = &mapplanes[node->planenum];
		ClipWindingEpsilon( w, plane->normal, plane->dist, ON_EPSILON, &front, &back, qtrue );
		assert( front != w );
		assert( back != w );
		FreeWinding( w );
		count = 0;
		if ( front )
			count = FilterPartitionWindingIntoTree_r( front, partitionIndex, node->children[0] );
		if ( back )
			count += FilterPartitionWindingIntoTree_r( back, partitionIndex, node->children[1] );
		return count;
	}

	FreeWinding( w );
	if ( node->opaque )
		return 0;
	for ( ref = node->collisionSurfReferences; ref; ref = ref->nextRef )
	{
		if ( ref->outputNumber == partitionIndex )
			return 0;
	}
	ref = new drawSurfRef_t;
	ref->outputNumber = partitionIndex;
	ref->nextRef = node->collisionSurfReferences;
	node->collisionSurfReferences = ref;
	return 1;
}

static void FilterPartitionsIntoTree( node_t *headnode )
{
	int						partitionIndex;
	collisionPartition_t	*partition;
	int						triIndex;
	collisionTri_t			*tri;
	winding_t				*w;

	for ( partitionIndex = collGlob.firstPartition; partitionIndex < collGlob.partitionCount; partitionIndex++ )
	{
		partition = &collGlob.partitions[partitionIndex];
		tri = partition->tris;
		for ( triIndex = 0; triIndex < partition->triCount; triIndex++, tri++ )
		{
			w = AllocWinding( 3 );
			w->numpoints = 3;
			Vec3Copy( collGlob.verts[tri->vertIndices[0]].xyz, w->p[0] );
			Vec3Copy( collGlob.verts[tri->vertIndices[1]].xyz, w->p[1] );
			Vec3Copy( collGlob.verts[tri->vertIndices[2]].xyz, w->p[2] );
			FilterPartitionWindingIntoTree_r( w, partitionIndex, headnode );
		}
	}
}

static collideBox_t *CollideBoxForList( collideBox_t *list, int count )
{
	collideBox_t	*box;
	collideBox_t	*child;

	if ( count == 1 )
		return list;
	box = new collideBox_t;
	box->partition = NULL;
	box->children = list;
	box->next = NULL;
	ClearBounds( box->mins, box->maxs );
	for ( child = list; child; child = child->next )
		ExpandBounds( child->mins, child->maxs, box->mins, box->maxs );
	return box;
}

static int ComparePartitionMaterials( const collisionPartition_t *partition0, const collisionPartition_t *partition1 )
{
	int		diff;

	diff = partition0->tris->ds->contents - partition1->tris->ds->contents;
	if ( diff )
		return diff;
	return partition0->tris->ds->mtlTex->surfaceFlags - partition1->tris->ds->mtlTex->surfaceFlags;
}

static int ComparePartitionsByMaterial( const void *e0, const void *e1 )
{
	const collisionPartition_t	*partition0;
	const collisionPartition_t	*partition1;

	partition0 = *(const collisionPartition_t **)e0;
	partition1 = *(const collisionPartition_t **)e1;
	return ComparePartitionMaterials( partition0, partition1 );
}

static collideBox_t *AllocCollideBox( collisionPartition_t *partition, collideBox_t *next )
{
	collideBox_t	*box;

	box = new collideBox_t;
	Vec3Copy( partition->mins, box->mins );
	Vec3Copy( partition->maxs, box->maxs );
	box->partition = partition;
	box->children = NULL;
	box->next = next;
	return box;
}

#line 935
static void BuildLeafCollideBoxes( node_t *leaf )
{
	collisionPartition_t	*partitions[MAX_COLLISION_PARTITIONS];
	int						partitionCount;
	drawSurfRef_t			*ref;
	int						partitionIndexFirst;
	int						partitionIndex;
	collideBox_t			*list;
	collisionPartition_t	*partition;

	assert( leaf->planenum == PLANENUM_LEAF );
	if ( !leaf->collisionSurfReferences )
		return;

	partitionCount = 0;
	for ( ref = leaf->collisionSurfReferences; ref; ref = ref->nextRef )
	{
		partitions[partitionCount++] = &collGlob.partitions[ref->outputNumber];
	}

	qsort( partitions, partitionCount, sizeof( partitions[0] ), ComparePartitionsByMaterial );

	for ( partitionIndexFirst = 0; partitionIndexFirst < partitionCount; partitionIndexFirst = partitionIndex )
	{
		partition = partitions[partitionIndexFirst];
		list = AllocCollideBox( partition, NULL );
		for ( partitionIndex = partitionIndexFirst + 1; partitionIndex < partitionCount; partitionIndex++ )
		{
			if ( ComparePartitionMaterials( partitions[partitionIndex], partition ) )
			{
				break;
			}
			list = AllocCollideBox( partitions[partitionIndex], list );
		}

		sanityCheck( leaf->collideBoxList == NULL || partitionIndexFirst != 0 );
		list = CollideBoxForList( list, partitionIndex - partitionIndexFirst );
		list->next = leaf->collideBoxList;
		leaf->collideBoxList = list;
	}
}

#line 978
static void BuildCollideBoxes_r( node_t *node )
{
	for ( ;; )
	{
		assert( node );
		if ( node->planenum == PLANENUM_LEAF )
			break;
		BuildCollideBoxes_r( node->children[0] );
		node = node->children[1];
	}
	BuildLeafCollideBoxes( node );
}

static void EmitCollisionVerts( void )
{
	int					vertIndex;
	CollisionVert		*vert;
	dcollisionVert_t	*out;

	for ( vertIndex = collGlob.firstVert; vertIndex < collGlob.vertCount; vertIndex++ )
	{
		vert = &collGlob.verts[vertIndex];
		if ( !vert->useCount )
		{
			vert->diskIndex = -1;
			continue;
		}
		if ( collisionVertCount == MAX_MAP_COLLISIONVERTS )
			Error( "MAX_MAP_COLLISIONVERTS (%i) exceeded", MAX_MAP_COLLISIONVERTS );
		vert->diskIndex = collisionVertCount;
		out = &collisionVerts[collisionVertCount];
		out->checkStamp = 0;
		Vec3Copy( vert->xyz, out->xyz );
		collisionVertCount++;
	}
}

static void EmitCollisionEdges( void )
{
	int					edgeIndex;
	CollisionEdge		*edge;
	dcollisionEdge_t	*out;

	for ( edgeIndex = collGlob.firstEdge; edgeIndex < collGlob.edgeCount; edgeIndex++ )
	{
		edge = &collGlob.edges[edgeIndex];
		if ( edge->isInterior )
		{
			edge->diskIndex = -1;
			continue;
		}
		if ( collisionEdgeCount == MAX_MAP_COLLISIONEDGES )
			Error( "MAX_MAP_COLLISIONEDGES (%i) exceeded", MAX_MAP_COLLISIONEDGES );
		edge->diskIndex = collisionEdgeCount;
		out = &collisionEdges[collisionEdgeCount];
		out->checkStamp = 0;
		Vec3Copy( edge->origin, out->origin );
		AxisCopy( edge->axis, out->axis );
		out->length = edge->length;
		collisionEdgeCount++;
	}
}

static void EmitCollisionTris( collisionTri_t *tris, int triCount )
{
	int					triIndex;
	dcollisionTri_t		*out;

	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		if ( collisionTriCount == MAX_MAP_COLLISIONTRIS )
			Error( "MAX_MAP_COLLISIONTRIS (%i) exceeded", MAX_MAP_COLLISIONTRIS );
		out = &collisionTris[collisionTriCount];
		Vec4Copy( tris[triIndex].plane, out->plane );
		Vec4Copy( tris[triIndex].svec, out->svec );
		Vec4Copy( tris[triIndex].tvec, out->tvec );
		out->verts[0] = collGlob.verts[tris[triIndex].vertIndices[0]].diskIndex;
		out->verts[1] = collGlob.verts[tris[triIndex].vertIndices[1]].diskIndex;
		out->verts[2] = collGlob.verts[tris[triIndex].vertIndices[2]].diskIndex;
		out->edges[0] = collGlob.edges[tris[triIndex].edgeIndices[0]].diskIndex;
		out->edges[1] = collGlob.edges[tris[triIndex].edgeIndices[1]].diskIndex;
		out->edges[2] = collGlob.edges[tris[triIndex].edgeIndices[2]].diskIndex;
		collisionTriCount++;
	}
}

static unsigned char EmitCollisionBorders( collisionTri_t *tris, int triCount )
{
	int					triIndex;
	int					edgeIndex;
	collisionTri_t		*tri;
	CollisionEdge		*edge;
	dcollisionBorder_t	*border;
	float				length;
	const float			*start;
	unsigned char		borderCount;

	borderCount = 0;
	for ( triIndex = 0; triIndex < triCount; triIndex++ )
	{
		tri = &tris[triIndex];
		edgeIndex = 0;
		do
		{
			edge = &collGlob.edges[tri->edgeIndices[edgeIndex]];
			if ( edge->isInterior || !edge->isBorder )
				continue;
			if ( edge->contents )
				edge->isBorder = qfalse;
			if ( collisionBorderCount == MAX_MAP_COLLISIONBORDERS )
				Error( "MAX_MAP_COLLISIONBORDERS (%i) exceeded", MAX_MAP_COLLISIONBORDERS );
			border = &collisionBorders[collisionBorderCount];
			border->distEq[0] = -edge->axis[2][1];
			border->distEq[1] = edge->axis[2][0];
			length = Vec2Normalize( border->distEq );
			if ( length == 0 )
				continue;
			border->distEq[2] = Vec2Dot( edge->origin, border->distEq );
			if ( Vec2Dot( collGlob.verts[edge->oppositeVert].xyz, border->distEq ) - border->distEq[2] < 0 )
			{
				start = edge->origin;
				border->zSlope = edge->axis[2][2] / length;
			}
			else
			{
				Vec3Negate( border->distEq, border->distEq );
				start = collGlob.verts[edge->vertIndex[1]].xyz;
				border->zSlope = -( edge->axis[2][2] / length );
			}
			border->zBase = start[2];
			border->start = border->distEq[1] * start[0] - start[1] * border->distEq[0];
			border->length = length * edge->length;
			collisionBorderCount++;
			borderCount++;
		} while ( ++edgeIndex < 3 );
	}
	return borderCount;
#line 1112
}

#line 1129
static void EmitCollisionPartitions( void )
{
	int						partitionIndex;
	collisionPartition_t	*partition;
	dcollisionPartition_t	*diskPartition;

	for ( partitionIndex = collGlob.firstPartition; partitionIndex < collGlob.partitionCount; partitionIndex++ )
	{
		if ( collisionPartCount == MAX_MAP_COLLISIONPARTITIONS )
			Error( "MAX_MAP_COLLISIONPARTITIONS (%i) exceeded", MAX_MAP_COLLISIONPARTITIONS );
		partition = &collGlob.partitions[partitionIndex];
		diskPartition = &collisionParts[collisionPartCount];
		diskPartition->checkStamp = 0;
		diskPartition->triCount = partition->triCount;
		assert( diskPartition->triCount == partition->triCount );
		diskPartition->firstTri = collisionTriCount;
		diskPartition->firstBorder = collisionBorderCount;
		EmitCollisionTris( partition->tris, partition->triCount );
		diskPartition->borderCount = EmitCollisionBorders( partition->tris, partition->triCount );
		collisionPartCount++;
	}
}

static void EmitCollision( void )
{
	EmitCollisionVerts();
	EmitCollisionEdges();
	EmitCollisionPartitions();
}

static int PartitionTriArray( collisionTri_t *triArray, int triCount )
{
	vec3_t		mins, maxs;
	vec3_t		size;
	vec3_t		excess;
	int			order[3];
	int			axisIndex;
	int			splitCount;
	bool		tooManyTris;

	TriArrayBounds( triArray, triCount, mins, maxs );
	tooManyTris = triCount != (unsigned char)triCount;
	Vec3Sub( maxs, mins, size );
	Vec3Sub( size, collGlob.maxPartitionSize, excess );
	if ( !tooManyTris && excess[0] < 0 && excess[1] < 0 && excess[2] < 0 )
		return 0;
	GetAxisOrder( excess, order );
	for ( axisIndex = 0; axisIndex < 3; axisIndex++ )
	{
		if ( !( excess[order[axisIndex]] > 0 ) )
			break;
		splitCount = SubdivideTriArray( triArray, triCount, order[axisIndex], SUBDIVIDE_FAILURE_ALLOWED );
		if ( splitCount )
			return splitCount;
	}
	if ( tooManyTris )
		return SubdivideTriArray( triArray, triCount, order[0], SUBDIVIDE_FAILURE_FORCE_SPLIT );
	return 0;
}

static void SubdivideTriPartition_r( collisionTri_t *triArray, int triCount )
{
	int		splitCount;

	while ( triCount >= 2 * collGlob.minPartitionTris )
	{
		splitCount = PartitionTriArray( triArray, triCount );
		if ( !splitCount )
			break;
		SubdivideTriPartition_r( triArray, splitCount );
		triCount -= splitCount;
		triArray += splitCount;
	}
}

static void BeginCollision( void )
{
	if ( collGlob.initialized )
	{
		collGlob.firstTri = collGlob.triCount;
		collGlob.firstVert = collGlob.vertCount;
		collGlob.firstEdge = collGlob.edgeCount;
		collGlob.firstPartition = collGlob.partitionCount;
		return;
	}
	collGlob.initialized = true;
	collGlob.firstTri = 0;
	collGlob.maxTris = MAX_COLLISION_TRIS;
	collGlob.triCount = 0;
	collGlob.tris = new collisionTri_t[MAX_COLLISION_TRIS];
	collGlob.firstVert = 0;
	collGlob.maxVerts = MAX_COLLISION_VERTS;
	collGlob.vertCount = 0;
	collGlob.verts = new CollisionVert[MAX_COLLISION_VERTS];
	collGlob.maxEdges = MAX_COLLISION_EDGES;
	collGlob.edgeCount = 0;
	collGlob.interiorEdgeCount = 0;
	collGlob.edges = new CollisionEdge[MAX_COLLISION_EDGES];
	memset( collGlob.edgeHash, 0, sizeof( collGlob.edgeHash ) );
	collGlob.firstPartition = 0;
	collGlob.maxPartitions = MAX_COLLISION_PARTITIONS;
	collGlob.partitionCount = 0;
	collGlob.partitions = new collisionPartition_t[MAX_COLLISION_PARTITIONS];
	collGlob.minPartitionTris = 5;
	Vec3Set( collGlob.maxPartitionSize, 64.0f, 64.0f, 64.0f );
	collGlob.maxPartitionSplitRatio = 0.5f;
}

static void BuildTriPartitions( void )
{
	AssignTriPartitionIds();
	SortTrisByPartitionId();
	ForEachTriPartition( SortTrisByMaterial );
	ForEachTriPartition( SubdivideTriPartition_r );
	ForEachTriPartition( FinishTriPartition );
}

extern "C" void FilterCollisionSurfsIntoTree( entity_t *entity, tree_t *tree )
{
	if ( !entity_num )
		printf( "\nbuilding curve/terrain collision...\n" );
	BeginCollision();
	AddCollisionSurfaces( entity );
	if ( collGlob.triCount == collGlob.firstTri )
		return;
	BuildTriPartitions();
	FilterPartitionsIntoTree( tree->headnode );
	BuildCollideBoxes_r( tree->headnode );
	EmitCollision();
}
