#ifndef __COM_VECTOR_H__
#define __COM_VECTOR_H__

#include "../../common/cmdlib.h"
#include "../../common/mathlib.h"

// Vector operations for C++ code.
//
// The C interface below provides the older vector operations used by the tools.
#ifdef __cplusplus

#ifndef __COM_MATH_H__
__inline float I_fabs( float val );
__inline int I_clamp( int val, int min, int max );
#endif

typedef struct cplane_s
{
	vec3_t normal;
	float dist;
	byte type;
	byte signbits;
	byte pad[2];
} cplane_t;

extern "C" {

extern const vec2_t vec2_origin;
extern const vec4_t vec4_origin;

int VecNCompareCustomEpsilon( const float *v0, const float *v1, float epsilon, int coordCount );
float Vec3Distance( const vec3_t p1, const vec3_t p2 );
float Vec3DistanceSq( const vec3_t p1, const vec3_t p2 );
float Vec3DistanceSqToSegment( const vec3_t point, const vec3_t start, const vec3_t dir, float length );
void Vec3Cross( const vec3_t v1, const vec3_t v2, vec3_t cross );
int Vec3MajorAxis( const vec3_t dir );
void Vec3ProjectionCoords( const vec3_t dir, int *xCoord, int *yCoord );
vec_t Vec3Normalize( vec3_t v );
float Vec2Normalize( float v[2] );
float Vec3NormalizeTo( const vec3_t v, vec3_t out );
void MakeNormalVectors( const vec3_t forward, vec3_t right, vec3_t up );
void AngleVectors( const vec3_t angles, vec3_t forward, vec3_t right, vec3_t up );
void PerpendicularVector( const vec3_t src, vec3_t dst );
void ProjectPointOntoVector( const vec3_t point, const vec3_t vStart, const vec3_t vEnd, vec3_t vProj );
float PointToLineDistSq( const vec3_t point, const vec3_t start, const vec3_t end );
float PointToBoxDistSq( const vec3_t point, const vec3_t mins, const vec3_t maxs );
void MatrixIdentity33( float out[3][3] );
void MatrixIdentity44( float out[4][4] );
void MatrixSet44( float out[4][4], const vec3_t origin, const vec3_t axis[3], float scale );
void MatrixMultiply( float in1[3][3], float in2[3][3], float out[3][3] );
void MatrixMultiplyEquals( const float left[3][3], float inout[3][3] );
void MatrixMultiply34( const float in1[3][4], const float in2[3][4], float out[3][4] );
void MatrixMultiply43( const float in1[4][3], const float in2[4][3], float out[4][3] );
void MatrixMultiply44( const float in1[4][4], const float in2[4][4], float out[4][4] );
void MatrixTranspose( const float in[3][3], float out[3][3] );
void MatrixTranspose44( const float in[4][4], float out[4][4] );
void MatrixInverse( const float in[3][3], float out[3][3] );
void MatrixInverse44( const float *mat, float *dst );
void MatrixInverseOrthogonal43( const float in[4][3], float out[4][3] );
void MatrixTransformVector( const vec3_t in1, const float in2[3][3], vec3_t out );
void MatrixTransformVector44( const vec4_t vec, const float mat[4][4], vec4_t out );
void InfinitePerspectiveMatrix( float mtx[4][4], float tanHalfFovX, float tanHalfFovY, float zNear );
void OrthographicMatrix( float mtx[4][4], float width, float height, float depth );
void MatrixForViewer( float mtx[4][4], const vec3_t origin, const vec3_t axis[3] );
void ClearBounds( vec3_t mins, vec3_t maxs );
void ClearBounds2D( vec2_t mins, vec2_t maxs );
void AddPointToBounds( const vec3_t v, vec3_t mins, vec3_t maxs );
void AddPointToBounds2D( const vec2_t v, vec2_t mins, vec2_t maxs );
int PointInBounds( const vec3_t v, const vec3_t mins, const vec3_t maxs );
int PointInBounds2D( const vec2_t v, const vec2_t mins, const vec2_t maxs );
int BoundsOverlap( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1 );
int BoundsOverlap2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1 );
int BoundsOverlapEpsilon( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1, float epsilon );
int BoundsOverlapEpsilon2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1, float epsilon );
void ExpandBounds( const vec3_t mins, const vec3_t maxs, vec3_t outMins, vec3_t outMaxs );
void ExpandBounds2D( const vec2_t mins, const vec2_t maxs, vec2_t outMins, vec2_t outMaxs );
void GetRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] );
void ExpandRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] );
void AxisCopy( vec3_t in[3], vec3_t out[3] );
void AxisTranspose( const vec3_t in[3], vec3_t out[3] );
void AxisTransformVector( const vec3_t axis[3], float x, float y, float z, vec3_t out );
void AnglesToAxis( const vec3_t angles, vec3_t axis[3] );
void YawToAxis( float yaw, vec3_t axis[3] );
void AxisToAngles( const vec3_t axis[3], vec3_t angles );
void AxisToSignedAngles( const vec3_t axis[3], vec3_t angles );
int IntersectPlanes( const float *plane[3], vec3_t xyz );
void SnapPointToIntersectingPlanes( const float *planes[3], vec3_t xyz, float snapGrid, float snapEpsilon );
void SnapPointToPlanes( const float (*planes)[4], int planeCount, vec3_t xyz, float snapGrid, float snapEpsilon );
qboolean PlaneFromPoints( vec4_t plane, const vec3_t a, const vec3_t b, const vec3_t c );
void SetPlaneSignbits( struct cplane_s *out );
int BoxOnPlaneSide( vec3_t emins, vec3_t emaxs, struct cplane_s *p );
vec_t Q_rint( vec_t in );
void SinCosDeg( float angle, float *s, float *c );
float FudgeFloat( float value, int fudge, int bits );
float SnapFloat( float value, float granularity, float epsilon );

}

__inline int Vec2CompareCustomEpsilon( const vec2_t v0, const vec2_t v1, float epsilon )
{
	return VecNCompareCustomEpsilon( v0, v1, epsilon, 2 );
}

__inline void Vec2Mul( const vec2_t a, const vec2_t b, vec2_t product )
{
	product[0] = a[0] * b[0];
	product[1] = a[1] * b[1];
}

__inline float Vec2Dot( const vec2_t a, const vec2_t b )
{
	return a[0] * b[0] + a[1] * b[1];
}

__inline void Vec2Mad( const vec2_t start, float scale, const vec2_t dir, vec2_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
}

__inline void Vec2Clear( vec2_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
}

__inline void Vec2Set( vec2_t v, float x, float y )
{
	v[0] = x;
	v[1] = y;
}

__inline void Vec2ScaleMad( float scale0, const vec2_t dir0, float scale1, const vec2_t dir1, vec2_t result )
{
	result[0] = scale0 * dir0[0] + scale1 * dir1[0];
	result[1] = scale0 * dir0[1] + scale1 * dir1[1];
}

__inline void Vec3Copy( const vec3_t from, vec3_t to )
{
	to[0] = from[0];
	to[1] = from[1];
	to[2] = from[2];
}

__inline void Vec3Avg( const vec3_t a, const vec3_t b, vec3_t avg )
{
	avg[0] = (a[0] + b[0]) * 0.5f;
	avg[1] = (a[1] + b[1]) * 0.5f;
	avg[2] = (a[2] + b[2]) * 0.5f;
}

inline bool Vec2Compare( const vec2_t a, const vec2_t b )
{
	return a[0] == b[0] && a[1] == b[1];
}

__inline float Vec2Length( const vec2_t v )
{
	return (float)sqrt( v[0] * v[0] + v[1] * v[1] );
}

__inline float Vec2LengthSq( const vec2_t v )
{
	return v[0] * v[0] + v[1] * v[1];
}

__inline void Vec3Clear( vec3_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
	v[2] = 0.0f;
}

__inline void Vec3Inverse( vec3_t v )
{
	v[0] = -v[0];
	v[1] = -v[1];
	v[2] = -v[2];
}

__inline void Vec3AddScalar( const vec3_t a, const float s, vec3_t sum )
{
	sum[0] = a[0] + s;
	sum[1] = a[1] + s;
	sum[2] = a[2] + s;
}

__inline void Vec3Set( vec3_t v, float x, float y, float z )
{
	v[0] = x;
	v[1] = y;
	v[2] = z;
}

__inline void Vec3Negate( const vec3_t from, vec3_t to )
{
	to[0] = -from[0];
	to[1] = -from[1];
	to[2] = -from[2];
}

__inline void Vec3Add( const vec3_t a, const vec3_t b, vec3_t sum )
{
	sum[0] = a[0] + b[0];
	sum[1] = a[1] + b[1];
	sum[2] = a[2] + b[2];
}

__inline void Vec3Sub( const vec3_t a, const vec3_t b, vec3_t diff )
{
	diff[0] = a[0] - b[0];
	diff[1] = a[1] - b[1];
	diff[2] = a[2] - b[2];
}

__inline void Vec3Lerp( const vec3_t start, const vec3_t end, float fraction, vec3_t result )
{
	result[0] = start[0] + fraction * (end[0] - start[0]);
	result[1] = start[1] + fraction * (end[1] - start[1]);
	result[2] = start[2] + fraction * (end[2] - start[2]);
}

__inline void Vec3Scale( const vec3_t v, float scale, vec3_t result )
{
	result[0] = v[0] * scale;
	result[1] = v[1] * scale;
	result[2] = v[2] * scale;
}

__inline void Vec4Add( const vec4_t a, const vec4_t b, vec4_t sum )
{
	sum[0] = a[0] + b[0];
	sum[1] = a[1] + b[1];
	sum[2] = a[2] + b[2];
	sum[3] = a[3] + b[3];
}

__inline void Vec3Mad( const vec3_t start, float scale, const vec3_t dir, vec3_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
	result[2] = start[2] + scale * dir[2];
}

__inline float Vec3Dot( const vec3_t a, const vec3_t b )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline bool Vec3Compare( const vec3_t a, const vec3_t b )
{
	return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

__inline float Vec3LengthSq( const vec3_t v )
{
	return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
}

__inline float Vec3Length( const vec3_t v )
{
	return (float)sqrt( v[0] * v[0] + v[1] * v[1] + v[2] * v[2] );
}

__inline void Vec3CopyOrClear( const vec3_t from, vec3_t to )
{
	if ( from )
	{
		to[0] = from[0];
		to[1] = from[1];
		to[2] = from[2];
	}
	else
	{
		to[0] = 0.0f;
		to[1] = 0.0f;
		to[2] = 0.0f;
	}
}

__inline void Vec3MadVec3Lerp( const vec3_t start, float scale, const vec3_t from, const vec3_t to, float fraction, vec3_t result )
{
	result[0] = start[0] + scale * (from[0] + fraction * (to[0] - from[0]));
	result[1] = start[1] + scale * (from[1] + fraction * (to[1] - from[1]));
	result[2] = start[2] + scale * (from[2] + fraction * (to[2] - from[2]));
}

__inline int Vec3IsOrthogonal( const vec3_t a, const vec3_t b )
{
	return I_fabs( Vec3Dot( a, b ) ) < 0.001f;
}

__inline void Vec3Mul( const vec3_t a, const vec3_t b, vec3_t product )
{
	product[0] = a[0] * b[0];
	product[1] = a[1] * b[1];
	product[2] = a[2] * b[2];
}

__inline int Vec3IsNormalized( const vec3_t v )
{
	return I_fabs( Vec3LengthSq( v ) - 1.0f ) < 0.002f;
}

__inline int Vec3CompareCustomEpsilon( const vec3_t v0, const vec3_t v1, float epsilon )
{
	return VecNCompareCustomEpsilon( v0, v1, epsilon, 3 );
}

__inline void Vec3CrossWithUp( const vec3_t v, vec3_t cross )
{
	Vec3Set( cross, v[1], -v[0], 0.0f );
}

__inline void Vec4Copy( const vec4_t from, vec4_t to )
{
	to[0] = from[0];
	to[1] = from[1];
	to[2] = from[2];
	to[3] = from[3];
}

__inline void Vec4Sub( const vec4_t a, const vec4_t b, vec4_t diff )
{
	diff[0] = a[0] - b[0];
	diff[1] = a[1] - b[1];
	diff[2] = a[2] - b[2];
	diff[3] = a[3] - b[3];
}

__inline void Vec4Lerp( const vec4_t start, const vec4_t end, float fraction, vec4_t result )
{
	result[0] = start[0] + fraction * (end[0] - start[0]);
	result[1] = start[1] + fraction * (end[1] - start[1]);
	result[2] = start[2] + fraction * (end[2] - start[2]);
	result[3] = start[3] + fraction * (end[3] - start[3]);
}

__inline const int Vec3CompareEpsilon( const vec3_t v0, const vec3_t v1 )
{
	return VecNCompareCustomEpsilon( v0, v1, 0.001f, 3 );
}

__inline void Vec4Clear( vec4_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
	v[2] = 0.0f;
	v[3] = 0.0f;
}

__inline void Vec4Set( vec4_t v, float x, float y, float z, float w )
{
	v[0] = x;
	v[1] = y;
	v[2] = z;
	v[3] = w;
}

__inline void Vec4Negate( const vec4_t from, vec4_t to )
{
	to[0] = -from[0];
	to[1] = -from[1];
	to[2] = -from[2];
	to[3] = -from[3];
}

__inline float Vec4Dot( const vec4_t a, const vec4_t b )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

inline bool Vec4Compare( const vec4_t a, const vec4_t b )
{
	return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

__inline float ShortLerpAsVec( short from, short to, float fraction )
{
	return from + fraction * (to - from);
}

__inline void Short2LerpAsVec2( const short from[2], const short to[2], float fraction, vec2_t result )
{
	result[0] = ShortLerpAsVec( from[0], to[0], fraction );
	result[1] = ShortLerpAsVec( from[1], to[1], fraction );
}

__inline void Vec2MadShort2Lerp( const vec2_t start, float scale, const short dir0[2], const short dir1[2], float fraction, vec2_t result )
{
	result[0] = start[0] + scale * ShortLerpAsVec( dir0[0], dir1[0], fraction );
	result[1] = start[1] + scale * ShortLerpAsVec( dir0[1], dir1[1], fraction );
}

__inline void Vec4MadShort4Lerp( const vec4_t start, float scale, const short dir0[4], const short dir1[4], float fraction, vec4_t result )
{
	result[0] = start[0] + scale * ShortLerpAsVec( dir0[0], dir1[0], fraction );
	result[1] = start[1] + scale * ShortLerpAsVec( dir0[1], dir1[1], fraction );
	result[2] = start[2] + scale * ShortLerpAsVec( dir0[2], dir1[2], fraction );
	result[3] = start[3] + scale * ShortLerpAsVec( dir0[3], dir1[3], fraction );
}

__inline void Vec2MadShort2( const vec2_t start, float scale, const short dir[2], vec2_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
}

__inline void Vec4MadShort4( const vec4_t start, float scale, const short dir[4], vec4_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
	result[2] = start[2] + scale * dir[2];
	result[3] = start[3] + scale * dir[3];
}

__inline void Vec4Scale( const vec4_t v, float scale, vec4_t result )
{
	result[0] = v[0] * scale;
	result[1] = v[1] * scale;
	result[2] = v[2] * scale;
	result[3] = v[3] * scale;
}

__inline void Vec4Mad( const vec4_t start, float scale, const vec4_t dir, vec4_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
	result[2] = start[2] + scale * dir[2];
	result[3] = start[3] + scale * dir[3];
}

__inline void Short4ScaleAsVec4( const short from[4], float scale, vec4_t to )
{
	to[0] = from[0] * scale;
	to[1] = from[1] * scale;
	to[2] = from[2] * scale;
	to[3] = from[3] * scale;
}

__inline float FloatLerp( float from, float to, float fraction )
{
	return from + (to - from) * fraction;
}

__inline void Short2CopyAsVec2( const short from[2], vec2_t to )
{
	to[0] = from[0];
	to[1] = from[1];
}

__inline float Vec4LengthSq( const vec4_t v )
{
	return v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3];
}

inline void Byte4Copy( const unsigned char from[4], unsigned char to[4] );

inline bool Byte4Compare( const unsigned char a[4], const unsigned char b[4] )
{
	return *(const int *)a == *(const int *)b;
}

__inline void Byte4SetRgba( unsigned char color[4], unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
	color[0] = r;
	color[1] = g;
	color[2] = b;
	color[3] = a;
}

// Native color order is BGRA.
__inline void Byte4CopyRgbaToNativeColor( const unsigned char from[4], unsigned char to[4] )
{
	Byte4SetRgba( to, from[2], from[1], from[0], from[3] );
}

// Return a native BGRA word.
__inline unsigned int Byte4GetPackedNativeColor( unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
	return b | ( g << 8 ) | ( r << 16 ) | ( a * 0x1000000u );
}

// Scale, round and clamp each channel.
__inline void Byte4PackRgba( const vec4_t from, unsigned char to[4] )
{
	to[0] = I_clamp( floor( from[0] * 255.0f + 0.5f ), 0, 255 );
	to[1] = I_clamp( floor( from[1] * 255.0f + 0.5f ), 0, 255 );
	to[2] = I_clamp( floor( from[2] * 255.0f + 0.5f ), 0, 255 );
	to[3] = I_clamp( floor( from[3] * 255.0f + 0.5f ), 0, 255 );
}

__inline void Byte4UnpackRgba( const unsigned char from[4], vec4_t to )
{
	to[0] = from[0] * ( 1.0f / 255.0f );
	to[1] = from[1] * ( 1.0f / 255.0f );
	to[2] = from[2] * ( 1.0f / 255.0f );
	to[3] = from[3] * ( 1.0f / 255.0f );
}

// Pack channels in native BGRA order.
__inline void Byte4PackNativeColor( const vec4_t from, unsigned char to[4] )
{
	to[2] = I_clamp( floor( from[0] * 255.0f + 0.5f ), 0, 255 );
	to[1] = I_clamp( floor( from[1] * 255.0f + 0.5f ), 0, 255 );
	to[0] = I_clamp( floor( from[2] * 255.0f + 0.5f ), 0, 255 );
	to[3] = I_clamp( floor( from[3] * 255.0f + 0.5f ), 0, 255 );
}

// Unpack native BGRA channels.
__inline void Byte4UnpackNativeColor( const unsigned char from[4], vec4_t to )
{
	to[0] = from[2] * ( 1.0f / 255.0f );
	to[1] = from[1] * ( 1.0f / 255.0f );
	to[2] = from[0] * ( 1.0f / 255.0f );
	to[3] = from[3] * ( 1.0f / 255.0f );
}

#else // !__cplusplus

#ifndef __COM_MATH_H__
__inline float I_fabs( float val );
#endif

typedef struct cplane_s
{
	vec3_t normal;
	float dist;
	byte type;
	byte signbits;
	byte pad[2];
} cplane_t;

extern const vec2_t vec2_origin;
extern const vec4_t vec4_origin;

int VecNCompareCustomEpsilon( const float *v0, const float *v1, float epsilon, int coordCount );
float Vec3Distance( const vec3_t p1, const vec3_t p2 );
float Vec3DistanceSq( const vec3_t p1, const vec3_t p2 );
float Vec3DistanceSqToSegment( const vec3_t point, const vec3_t start, const vec3_t dir, float length );
void Vec3Cross( const vec3_t v1, const vec3_t v2, vec3_t cross );
int Vec3MajorAxis( const vec3_t dir );
void Vec3ProjectionCoords( const vec3_t dir, int *xCoord, int *yCoord );
vec_t Vec3Normalize( vec3_t v );
float Vec2Normalize( float v[2] );
float Vec3NormalizeTo( const vec3_t v, vec3_t out );
void MakeNormalVectors( const vec3_t forward, vec3_t right, vec3_t up );
void AngleVectors( const vec3_t angles, vec3_t forward, vec3_t right, vec3_t up );
void PerpendicularVector( const vec3_t src, vec3_t dst );
void ProjectPointOntoVector( const vec3_t point, const vec3_t vStart, const vec3_t vEnd, vec3_t vProj );
float PointToLineDistSq( const vec3_t point, const vec3_t start, const vec3_t end );
float PointToBoxDistSq( const vec3_t point, const vec3_t mins, const vec3_t maxs );
void MatrixIdentity33( float out[3][3] );
void MatrixIdentity44( float out[4][4] );
void MatrixSet44( float out[4][4], const vec3_t origin, const vec3_t axis[3], float scale );
void MatrixMultiply( float in1[3][3], float in2[3][3], float out[3][3] );
void MatrixMultiplyEquals( const float left[3][3], float inout[3][3] );
void MatrixMultiply34( const float in1[3][4], const float in2[3][4], float out[3][4] );
void MatrixMultiply43( const float in1[4][3], const float in2[4][3], float out[4][3] );
void MatrixMultiply44( const float in1[4][4], const float in2[4][4], float out[4][4] );
void MatrixTranspose( const float in[3][3], float out[3][3] );
void MatrixTranspose44( const float in[4][4], float out[4][4] );
void MatrixInverse( const float in[3][3], float out[3][3] );
void MatrixInverse44( const float *mat, float *dst );
void MatrixInverseOrthogonal43( const float in[4][3], float out[4][3] );
void MatrixTransformVector( const vec3_t in1, const float in2[3][3], vec3_t out );
void MatrixTransformVector44( const vec4_t vec, const float mat[4][4], vec4_t out );
void InfinitePerspectiveMatrix( float mtx[4][4], float tanHalfFovX, float tanHalfFovY, float zNear );
void OrthographicMatrix( float mtx[4][4], float width, float height, float depth );
void MatrixForViewer( float mtx[4][4], const vec3_t origin, const vec3_t axis[3] );
void ClearBounds( vec3_t mins, vec3_t maxs );
void ClearBounds2D( vec2_t mins, vec2_t maxs );
void AddPointToBounds( const vec3_t v, vec3_t mins, vec3_t maxs );
void AddPointToBounds2D( const vec2_t v, vec2_t mins, vec2_t maxs );
int PointInBounds( const vec3_t v, const vec3_t mins, const vec3_t maxs );
int PointInBounds2D( const vec2_t v, const vec2_t mins, const vec2_t maxs );
int BoundsOverlap( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1 );
int BoundsOverlap2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1 );
int BoundsOverlapEpsilon( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1, float epsilon );
int BoundsOverlapEpsilon2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1, float epsilon );
void ExpandBounds( const vec3_t mins, const vec3_t maxs, vec3_t outMins, vec3_t outMaxs );
void ExpandBounds2D( const vec2_t mins, const vec2_t maxs, vec2_t outMins, vec2_t outMaxs );
void GetRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] );
void ExpandRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] );
void AxisCopy( vec3_t in[3], vec3_t out[3] );
void AxisTranspose( const vec3_t in[3], vec3_t out[3] );
void AxisTransformVector( const vec3_t axis[3], float x, float y, float z, vec3_t out );
void AnglesToAxis( const vec3_t angles, vec3_t axis[3] );
void YawToAxis( float yaw, vec3_t axis[3] );
void AxisToAngles( const vec3_t axis[3], vec3_t angles );
void AxisToSignedAngles( const vec3_t axis[3], vec3_t angles );
int IntersectPlanes( const float *plane[3], vec3_t xyz );
void SnapPointToIntersectingPlanes( const float *planes[3], vec3_t xyz, float snapGrid, float snapEpsilon );
void SnapPointToPlanes( const float (*planes)[4], int planeCount, vec3_t xyz, float snapGrid, float snapEpsilon );
qboolean PlaneFromPoints( vec4_t plane, const vec3_t a, const vec3_t b, const vec3_t c );
void SetPlaneSignbits( struct cplane_s *out );
int BoxOnPlaneSide( vec3_t emins, vec3_t emaxs, struct cplane_s *p );
vec_t Q_rint( vec_t in );
void SinCosDeg( float angle, float *s, float *c );
float FudgeFloat( float value, int fudge, int bits );
float SnapFloat( float value, float granularity, float epsilon );

__inline int Vec2CompareCustomEpsilon( const vec2_t v0, const vec2_t v1, float epsilon )
{
	return VecNCompareCustomEpsilon( v0, v1, epsilon, 2 );
}

__inline void Vec2Mul( const vec2_t a, const vec2_t b, vec2_t product )
{
	product[0] = a[0] * b[0];
	product[1] = a[1] * b[1];
}

__inline float Vec2Dot( const vec2_t a, const vec2_t b )
{
	return a[0] * b[0] + a[1] * b[1];
}

__inline void Vec2Mad( const vec2_t start, float scale, const vec2_t dir, vec2_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
}

__inline void Vec2Clear( vec2_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
}

__inline void Vec2Set( vec2_t v, float x, float y )
{
	v[0] = x;
	v[1] = y;
}

__inline void Vec2ScaleMad( float scale0, const vec2_t dir0, float scale1, const vec2_t dir1, vec2_t result )
{
	result[0] = scale0 * dir0[0] + scale1 * dir1[0];
	result[1] = scale0 * dir0[1] + scale1 * dir1[1];
}

__inline void Vec3Copy( const vec3_t from, vec3_t to )
{
	to[0] = from[0];
	to[1] = from[1];
	to[2] = from[2];
}

__inline void Vec3Avg( const vec3_t a, const vec3_t b, vec3_t avg )
{
	avg[0] = (a[0] + b[0]) * 0.5f;
	avg[1] = (a[1] + b[1]) * 0.5f;
	avg[2] = (a[2] + b[2]) * 0.5f;
}

__inline float Vec2LengthSq( const vec2_t v )
{
	return v[0] * v[0] + v[1] * v[1];
}

__inline void Vec3Clear( vec3_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
	v[2] = 0.0f;
}

__inline void Vec3Inverse( vec3_t v )
{
	v[0] = -v[0];
	v[1] = -v[1];
	v[2] = -v[2];
}

__inline void Vec3AddScalar( const vec3_t a, const float s, vec3_t sum )
{
	sum[0] = a[0] + s;
	sum[1] = a[1] + s;
	sum[2] = a[2] + s;
}

__inline void Vec3Set( vec3_t v, float x, float y, float z )
{
	v[0] = x;
	v[1] = y;
	v[2] = z;
}

__inline void Vec3Negate( const vec3_t from, vec3_t to )
{
	to[0] = -from[0];
	to[1] = -from[1];
	to[2] = -from[2];
}

__inline void Vec3Add( const vec3_t a, const vec3_t b, vec3_t sum )
{
	sum[0] = a[0] + b[0];
	sum[1] = a[1] + b[1];
	sum[2] = a[2] + b[2];
}

__inline void Vec3Sub( const vec3_t a, const vec3_t b, vec3_t diff )
{
	diff[0] = a[0] - b[0];
	diff[1] = a[1] - b[1];
	diff[2] = a[2] - b[2];
}

__inline void Vec3Lerp( const vec3_t start, const vec3_t end, float fraction, vec3_t result )
{
	result[0] = start[0] + fraction * (end[0] - start[0]);
	result[1] = start[1] + fraction * (end[1] - start[1]);
	result[2] = start[2] + fraction * (end[2] - start[2]);
}

__inline void Vec3Scale( const vec3_t v, float scale, vec3_t result )
{
	result[0] = v[0] * scale;
	result[1] = v[1] * scale;
	result[2] = v[2] * scale;
}

__inline void Vec4Add( const vec4_t a, const vec4_t b, vec4_t sum )
{
	sum[0] = a[0] + b[0];
	sum[1] = a[1] + b[1];
	sum[2] = a[2] + b[2];
	sum[3] = a[3] + b[3];
}

__inline void Vec3Mad( const vec3_t start, float scale, const vec3_t dir, vec3_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
	result[2] = start[2] + scale * dir[2];
}

__inline byte Vec3Compare( const vec3_t a, const vec3_t b )
{
	return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

__inline float Vec3Dot( const vec3_t a, const vec3_t b )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

__inline float Vec3LengthSq( const vec3_t v )
{
	return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
}

__inline float Vec3Length( const vec3_t v )
{
	return (float)sqrt( v[0] * v[0] + v[1] * v[1] + v[2] * v[2] );
}

__inline float Vec2Length( const vec2_t v )
{
	return (float)sqrt( v[0] * v[0] + v[1] * v[1] );
}

__inline int Vec3CompareEpsilon( const vec3_t v0, const vec3_t v1 )
{
	return VecNCompareCustomEpsilon( v0, v1, 0.001f, 3 );
}

__inline void Vec3Mul( const vec3_t a, const vec3_t b, vec3_t product )
{
	product[0] = a[0] * b[0];
	product[1] = a[1] * b[1];
	product[2] = a[2] * b[2];
}

__inline int Vec3IsNormalized( const vec3_t v )
{
	return I_fabs( Vec3LengthSq( v ) - 1.0f ) < 0.002f;
}

__inline int Vec3CompareCustomEpsilon( const vec3_t v0, const vec3_t v1, float epsilon )
{
	return VecNCompareCustomEpsilon( v0, v1, epsilon, 3 );
}

__inline void Vec3CrossWithUp( const vec3_t v, vec3_t cross )
{
	Vec3Set( cross, v[1], -v[0], 0.0f );
}

__inline void Vec4Copy( const vec4_t from, vec4_t to )
{
	to[0] = from[0];
	to[1] = from[1];
	to[2] = from[2];
	to[3] = from[3];
}

__inline void Vec4Lerp( const vec4_t start, const vec4_t end, float fraction, vec4_t result )
{
	result[0] = start[0] + fraction * (end[0] - start[0]);
	result[1] = start[1] + fraction * (end[1] - start[1]);
	result[2] = start[2] + fraction * (end[2] - start[2]);
	result[3] = start[3] + fraction * (end[3] - start[3]);
}

__inline void Vec4Clear( vec4_t v )
{
	v[0] = 0.0f;
	v[1] = 0.0f;
	v[2] = 0.0f;
	v[3] = 0.0f;
}

__inline void Vec4Set( vec4_t v, float x, float y, float z, float w )
{
	v[0] = x;
	v[1] = y;
	v[2] = z;
	v[3] = w;
}

__inline void Vec4Negate( const vec4_t from, vec4_t to )
{
	to[0] = -from[0];
	to[1] = -from[1];
	to[2] = -from[2];
	to[3] = -from[3];
}

__inline float Vec4Dot( const vec4_t a, const vec4_t b )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

__inline void Vec4Scale( const vec4_t v, float scale, vec4_t result )
{
	result[0] = v[0] * scale;
	result[1] = v[1] * scale;
	result[2] = v[2] * scale;
	result[3] = v[3] * scale;
}

__inline void Vec4Mad( const vec4_t start, float scale, const vec4_t dir, vec4_t result )
{
	result[0] = start[0] + scale * dir[0];
	result[1] = start[1] + scale * dir[1];
	result[2] = start[2] + scale * dir[2];
	result[3] = start[3] + scale * dir[3];
}

__inline float Vec4LengthSq( const vec4_t v )
{
	return v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3];
}

#endif // __cplusplus

#endif
