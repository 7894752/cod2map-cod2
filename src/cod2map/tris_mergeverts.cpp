#include "../common/cmdlib.h"
#include "../common/mathlib.h"
#include "../src/universal/com_math.h"
#include "qbsp.h"
#include "../common/q_shared.h"
#include "../src/universal/assertive.h"
#include "../common/q_round.h"
#include "tris.h"
#include "tris_auxdata.h"

#line 10
// Merge nearby vertices using a rounded-position grid hash, snap them to the
// average position on a 1/1024 grid, and remove repeated points, spikes
// and repeated loops from indexed windings.

#line 16
#define	MERGE_VERT_HASH_SIZE	0x4000
#define	MAX_WINDING_LOOPS		512

int RemoveWindingSpikes( int ptCount, int *indices, void *auxData, int auxElemSize );

static int mergeVertHash[MERGE_VERT_HASH_SIZE];

static int HashGridPoint( int x, int y, int z )
{
	return (x * 7731 - y * 7737 - z * 911) & (MERGE_VERT_HASH_SIZE - 1);
}

static const float *VertAtIndex( const float *baseVert, int vertIndex, unsigned int vertStride )
{
	return (const float *)((const byte *)baseVert + vertIndex * vertStride);
}

// Advance to the next vertex by its byte stride.
static const float *NextVert( const float *vert, unsigned int vertStride )
{
	return (const float *)((const byte *)vert + vertStride);
}

static int HashVert( float x, float y, float z )
{
	return (FastRound( x ) * 7731 - FastRound( y ) * 7737 - FastRound( z ) * 911) & (MERGE_VERT_HASH_SIZE - 1);
}

#line 63
int *MergeCloseVerts( const float *baseVert, int coordCount, unsigned int vertStride, int vertCount, float epsilon )
{
	int			*vertRemap;
	int			*nextInHash;
	int			vertIndex;
	int			otherIndex;
	const float	*vert;
	int			hashIndex;
	int			mins[3];
	int			maxs[3];
	int			x;
	int			y;
	int			z;

	assertWithFloat( epsilon < 0.5f, epsilon );

	assert( baseVert );
	assertWithInt( coordCount == 2 || coordCount == 3, coordCount );
	assertWithInt( vertStride >= sizeof( baseVert[0] ) * coordCount, vertStride );
	assertWithInt( vertCount >= 0, vertCount );

	memset( mergeVertHash, 0xff, sizeof( mergeVertHash ) );
	vertRemap = new int[vertCount];
	nextInHash = new int[vertCount];
	vert = baseVert;
	for ( vertIndex = 0; vertIndex < vertCount; vertIndex++ )
	{
		if ( coordCount == 3 )
			hashIndex = HashVert( vert[0], vert[1], vert[2] );
		else
			hashIndex = HashVert( vert[0], vert[1], 0.0f );
		nextInHash[vertIndex] = mergeVertHash[hashIndex];
		mergeVertHash[hashIndex] = vertIndex;
		vertRemap[vertIndex] = vertIndex;

		mins[0] = FastRound( vert[0] - epsilon );
		maxs[0] = FastRound( vert[0] + epsilon );
		mins[1] = FastRound( vert[1] - epsilon );
		maxs[1] = FastRound( vert[1] + epsilon );
		if ( coordCount == 3 )
		{
			mins[2] = FastRound( vert[2] - epsilon );
			maxs[2] = FastRound( vert[2] + epsilon );
		}
		else
		{
			mins[2] = 0;
			maxs[2] = 0;
		}
		for ( z = mins[2]; z <= maxs[2]; z++ )
		{
			for ( y = mins[1]; y <= maxs[1]; y++ )
			{
				for ( x = mins[0]; x <= maxs[0]; x++ )
				{
					otherIndex = mergeVertHash[HashGridPoint( x, y, z )];
					if ( otherIndex == vertIndex )
						otherIndex = nextInHash[otherIndex];
					for ( ; otherIndex >= 0; otherIndex = nextInHash[otherIndex] )
					{
						if ( VecNCompareCustomEpsilon( VertAtIndex( baseVert, otherIndex, vertStride ), vert, epsilon, coordCount ) )
							vertRemap[vertIndex] = vertRemap[otherIndex];
					}
				}
			}
		}
		vert = NextVert( vert, vertStride );
	}
	delete[] nextInHash;
	return vertRemap;
}

void FreeMergedVerts( int *vertRemap )
{
	delete[] vertRemap;
}

#line 157
void SnapMergedVerts( float *baseVert, unsigned int vertStride, int vertCount, int originalVertCount, const int *indexMap )
{
	vec3_t		*sum;
	int			*addendCount;
	int			curVertIndex;
	int			mappedVertIndex;
	float		*vert;
	float		scale;
	sum = new vec3_t[vertCount];
	memset( sum, 0, vertCount * sizeof( sum[0] ) );
	addendCount = new int[vertCount];
	memset( addendCount, 0, vertCount * sizeof( addendCount[0] ) );

	vert = (float *)((byte *)baseVert + originalVertCount * vertStride);
	for ( curVertIndex = originalVertCount; curVertIndex < vertCount; curVertIndex++ )
	{
		mappedVertIndex = indexMap[curVertIndex];
		Vec3Add( vert, sum[mappedVertIndex], sum[mappedVertIndex] );
		addendCount[mappedVertIndex]++;
		vert = (float *)((byte *)vert + vertStride);
	}
	vert = (float *)((byte *)baseVert + originalVertCount * vertStride);
	for ( curVertIndex = originalVertCount; curVertIndex < vertCount; curVertIndex++ )
	{
		assert( indexMap[curVertIndex] <= curVertIndex );
		if ( indexMap[curVertIndex] == curVertIndex )
		{
			assert( addendCount[curVertIndex] );
			scale = 1.0f / addendCount[curVertIndex];
			Vec3Scale( sum[curVertIndex], scale, sum[curVertIndex] );
			sum[curVertIndex][0] = FastRound( sum[curVertIndex][0] * 1024.0f ) * (1.0f / 1024.0f);
			sum[curVertIndex][1] = FastRound( sum[curVertIndex][1] * 1024.0f ) * (1.0f / 1024.0f);
			sum[curVertIndex][2] = FastRound( sum[curVertIndex][2] * 1024.0f ) * (1.0f / 1024.0f);
		}
		Vec3Copy( sum[indexMap[curVertIndex]], vert );
		vert = (float *)((byte *)vert + vertStride);
	}

	delete[] addendCount;
	delete[] sum;
}

#line 200
static int FindLoopLength( int start, const int *indices, int ptCount )
{
	int		length;
	int		maxLength;

	assert( indices[start] != indices[(start + 1) % ptCount] );
	maxLength = ptCount / 2;
	for ( length = 2; length <= maxLength; length++ )
	{
		if ( indices[start] == indices[(start + length) % ptCount] )
			return length;
	}
	return 1;
}

// Dead-code reconstruction (not original source). This is an empty routine; no surviving caller or winding-loop declaration identifies it.
void FinishWindingLoops( void )
{
}

#line 242
static int FindWindingLoops( int ptCount, const int *indices, int *loopStart, int *loopLength, int loopLimit )
{
	int		start;
	int		length;
	int		loopCount;

	assert( ptCount >= 3 );
	assert( indices );
	assert( loopStart );
	assert( loopLength );
	assertWithInt( loopLimit > 0, loopLimit );

	loopCount = 0;

	for ( start = 0; start < ptCount; start++ )
	{
		length = FindLoopLength( start, indices, ptCount );
		sanityCheckMsg( length >= 1 && length < ptCount, va( "%i, %i", length, ptCount ) );
		if ( length > 1 )
		{
			if ( loopCount == loopLimit )
				Error( "More than %i loops in a winding", loopLimit );
			loopStart[loopCount] = start;
			loopLength[loopCount] = length;
			loopCount++;
		}
	}
	return loopCount;
}

static bool LoopsMatch( int start0, int start1, const int *indices, int ptCount, int length );

static int RemoveRepeatedLoop( int ptCount, int *indices, byte *auxData, int auxElemSize, const int *loopStart, const int *loopLength, int loopCount )
{
	int		loopIndex;
	int		otherIndex;
	int		start;
	int		length;
	int		moveCount;

	for ( loopIndex = 0; loopIndex < loopCount; loopIndex++ )
	{
		start = loopStart[loopIndex];
		length = loopLength[loopIndex];
		otherIndex = loopIndex + 1;
		while ( otherIndex < loopCount )
		{
			bool matches;
			if ( length == loopLength[otherIndex] )
			{
				matches = LoopsMatch( start, loopStart[otherIndex], indices, ptCount, length );
				if ( !matches )
					otherIndex++;
			}
			else
			{
				matches = false;
				otherIndex++;
			}
			if ( matches )
			{
				if ( length + start > ptCount )
					start = loopStart[otherIndex];
				moveCount = ptCount - length - start;
				memmove( &indices[start], &indices[start + length], moveCount * sizeof( indices[0] ) );
				if ( auxElemSize )
					memmove( auxData + start * auxElemSize, auxData + (start + length) * auxElemSize, moveCount * auxElemSize );
				return ptCount - length;
			}
		}
	}
	return ptCount;
#line 315
}

static bool LoopsMatch( int start0, int start1, const int *indices, int ptCount, int length )
{
	int		offset;

	if ( indices[start0] != indices[start1] )
		return false;
	for ( offset = 1; offset < length; offset++ )
	{
		if ( indices[(start0 + offset) % ptCount] != indices[(start1 + offset) % ptCount] )
			return false;
	}
	return true;
}

static int RemoveRepeatedLoops( int ptCount, int *indices, byte *auxData, int auxElemSize )
{
	int		loopStart[MAX_WINDING_LOOPS];
	int		loopLength[MAX_WINDING_LOOPS];
	int		loopCount;
	int		newPtCount;

	if ( ptCount < 6 )
		return ptCount;
	for ( loopCount = FindWindingLoops( ptCount, indices, loopStart, loopLength, MAX_WINDING_LOOPS ); loopCount > 1; loopCount = FindWindingLoops( ptCount, indices, loopStart, loopLength, MAX_WINDING_LOOPS ) )
	{
		newPtCount = RemoveRepeatedLoop( ptCount, indices, auxData, auxElemSize, loopStart, loopLength, loopCount );
		if ( newPtCount == ptCount )
			break;
		ptCount = newPtCount;
	}
	return ptCount;
}

int SnapWindingToMergedVerts( int firstVertIndex, int pointCount, const int *vertRemap, int *snappedWinding, void *auxData, int auxElemSize )
{
	int		pointIndex;
	int		snappedCount;
	int		ptCount;

	while ( pointCount && vertRemap[firstVertIndex] == vertRemap[firstVertIndex + pointCount - 1] )
		pointCount--;
	snappedWinding[0] = vertRemap[firstVertIndex];
	snappedCount = 0;
	for ( pointIndex = 1; pointIndex < pointCount; pointIndex++ )
	{
		if ( vertRemap[firstVertIndex + pointIndex] != snappedWinding[snappedCount] )
		{
			snappedCount++;
			snappedWinding[snappedCount] = vertRemap[firstVertIndex + pointIndex];
			if ( auxElemSize && pointIndex != snappedCount )
				CopyAuxData( auxElemSize, auxData, pointIndex, 1, auxData, snappedCount );
		}
	}
	ptCount = RemoveWindingSpikes( snappedCount + 1, snappedWinding, auxData, auxElemSize );
	return RemoveRepeatedLoops( ptCount, snappedWinding, (byte *)auxData, auxElemSize );
}
