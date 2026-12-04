#include "com_math.h"
#include "assertive.h"
#include "tangentspace.h"

#include <math.h>

static float *TangentSpace_Vertex( float *base, int stride, int index )
{
	return (float *)( (char *)base + stride * index );
}

void TangentSpace_TriangleTangents( const float *xyz0, const float *xyz1, const float *xyz2, const float *st0,
	const float *st1, const float *st2, vec3_t tangent, vec3_t binormal )
{
	float ds1, dt1, ds2, dt2;
	float edge1, edge2;
	int k;

	ds1 = st1[0] - st0[0];
	ds2 = st2[0] - st0[0];
	dt1 = st1[1] - st0[1];
	dt2 = st2[1] - st0[1];
	if ( ds1 * dt2 < ds2 * dt1 )
	{
		for ( k = 0; k < 3; k++ )
		{
			edge1 = xyz1[k] - xyz0[k];
			edge2 = xyz2[k] - xyz0[k];
			tangent[k] = edge2 * dt1 - edge1 * dt2;
			binormal[k] = edge1 * ds2 - edge2 * ds1;
		}
	}
	else
	{
		for ( k = 0; k < 3; k++ )
		{
			edge1 = xyz1[k] - xyz0[k];
			edge2 = xyz2[k] - xyz0[k];
			tangent[k] = edge1 * dt2 - edge2 * dt1;
			binormal[k] = edge2 * ds1 - edge1 * ds2;
		}
	}
	Vec3Normalize( tangent );
	Vec3Normalize( binormal );
}

static void TangentSpace_CalcTriangleTangents( const TangentSpaceSources *sources, int i0, int i1, int i2, vec3_t tangent,
	vec3_t binormal )
{
	TangentSpace_TriangleTangents( TangentSpace_Vertex( sources->xyz, sources->xyzStride, i0 ),
		TangentSpace_Vertex( sources->xyz, sources->xyzStride, i1 ),
		TangentSpace_Vertex( sources->xyz, sources->xyzStride, i2 ),
		TangentSpace_Vertex( sources->st, sources->stStride, i0 ),
		TangentSpace_Vertex( sources->st, sources->stStride, i1 ),
		TangentSpace_Vertex( sources->st, sources->stStride, i2 ),
		tangent, binormal );
}

static void TangentSpace_AddWeighted( const vec3_t dir, float weight, float *base, int stride, int index )
{
	float *v;

	v = TangentSpace_Vertex( base, stride, index );
	Vec3Mad( v, weight, dir, v );
}

static float TangentSpace_AngleBetween( const vec3_t a, const vec3_t b )
{
	float cosine;

	cosine = Vec3Dot( a, b );
	if ( cosine <= -1.0f )
		return -M_PI;
	if ( cosine >= 1.0f )
		return M_PI;
	return acos( cosine );
}

static void TangentSpace_CornerAngles( const TangentSpaceSources *sources, int i0, int i1, int i2, vec3_t angles )
{
	vec3_t edge[3];
	const float *xyz0;
	const float *xyz1;
	const float *xyz2;

	xyz0 = TangentSpace_Vertex( sources->xyz, sources->xyzStride, i0 );
	xyz1 = TangentSpace_Vertex( sources->xyz, sources->xyzStride, i1 );
	xyz2 = TangentSpace_Vertex( sources->xyz, sources->xyzStride, i2 );
	Vec3Sub( xyz0, xyz1, edge[2] );
	Vec3Sub( xyz1, xyz2, edge[0] );
	Vec3Sub( xyz2, xyz0, edge[1] );
	Vec3Normalize( edge[2] );
	Vec3Normalize( edge[0] );
	Vec3Normalize( edge[1] );
	angles[0] = TangentSpace_AngleBetween( edge[1], edge[2] );
	angles[1] = TangentSpace_AngleBetween( edge[2], edge[0] );
	angles[2] = TangentSpace_AngleBetween( edge[0], edge[1] );
}

#line 146
void CalculateTangentSpace( const TangentSpaceSources *sources, int vertCount, const unsigned short *indices,
	int indexCount )
{
	int i;
	int i0;
	int i1;
	int i2;
	vec3_t triTangent;
	vec3_t triBinormal;
	vec3_t angles;
	float *tangent;
	float *binormal;
	const float *normal;
	float d;

	assert( sources );
	assert( indices );
	assert( vertCount <= MAX_TANGENT_SPACE_VERTS );

	for ( i = 0; i < vertCount; i++ )
	{
		Vec3Clear( TangentSpace_Vertex( sources->tangent, sources->tangentStride, i ) );
		Vec3Clear( TangentSpace_Vertex( sources->binormal, sources->binormalStride, i ) );
	}

#line 174
	for ( i = 0; i < indexCount; i += 3 )
	{
		float *dst;
		i0 = indices[i + 0];
		i1 = indices[i + 1];
		i2 = indices[i + 2];
		assert( i0 >= 0 && i0 < vertCount );
		assert( i1 >= 0 && i1 < vertCount );
		assert( i2 >= 0 && i2 < vertCount );
		TangentSpace_CalcTriangleTangents( sources, i0, i1, i2, triTangent, triBinormal );
		TangentSpace_CornerAngles( sources, i0, i1, i2, angles );
		dst = TangentSpace_Vertex( sources->tangent, sources->tangentStride, i0 );
		Vec3Mad( dst, angles[0], triTangent, dst );
		dst = TangentSpace_Vertex( sources->tangent, sources->tangentStride, i1 );
		Vec3Mad( dst, angles[1], triTangent, dst );
		TangentSpace_AddWeighted( triTangent, angles[2], sources->tangent, sources->tangentStride, i2 );
		TangentSpace_AddWeighted( triBinormal, angles[0], sources->binormal, sources->binormalStride, i0 );
		TangentSpace_AddWeighted( triBinormal, angles[1], sources->binormal, sources->binormalStride, i1 );
		TangentSpace_AddWeighted( triBinormal, angles[2], sources->binormal, sources->binormalStride, i2 );
	}

	tangent = sources->tangent;
	binormal = sources->binormal;
	normal = sources->normal;
	for ( i = 0; i < vertCount; i++ )
	{
		d = -Vec3Dot( normal, tangent );
		Vec3Mad( tangent, d, normal, tangent );
		if ( Vec3Normalize( tangent ) < 0.001f )
		{
			Vec3Cross( binormal, normal, tangent );
			if ( Vec3Normalize( tangent ) < 0.001f )
				PerpendicularVector( normal, tangent );
		}
		Vec3Cross( normal, tangent, triBinormal );
		if ( Vec3Dot( triBinormal, binormal ) < 0 )
			Vec3Negate( triBinormal, binormal );
		else
			Vec3Copy( triBinormal, binormal );
		tangent = (float *)( (char *)tangent + sources->tangentStride );
		binormal = (float *)( (char *)binormal + sources->binormalStride );
		normal = (const float *)( (const char *)normal + sources->normalStride );
	}
}
