#pragma optimize( "y", on )
#include <math.h>
#pragma optimize( "", on )
#include "com_math.h"
#include "assertive.h"
#include "../../common/q_round.h"


#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif
#undef DEG2RAD
#undef RAD2DEG
#define DEG2RAD( a ) ( (a) * (M_PI / 180.0f) )
#define RAD2DEG( a ) ( ( (a) * 180.0f ) / M_PI )

#pragma optimize( "p", on )

const vec2_t vec2_origin = { 0, 0 };
const vec3_t vec3_origin = { 0, 0, 0 };
const vec4_t vec4_origin = { 0, 0, 0, 0 };
const float identityMatrix44[4][4] =
{
	{ 1, 0, 0, 0 },
	{ 0, 1, 0, 0 },
	{ 0, 0, 1, 0 },
	{ 0, 0, 0, 1 }
};

#define NUMVERTEXNORMALS 162

vec3_t bytedirs[NUMVERTEXNORMALS] =
{
	{  -0.525731f,   0.000000f,   0.850651f }, {  -0.442863f,   0.238856f,   0.864188f },
	{  -0.295242f,   0.000000f,   0.955423f }, {  -0.309017f,   0.500000f,   0.809017f },
	{  -0.162460f,   0.262866f,   0.951056f }, {   0.000000f,   0.000000f,   1.000000f },
	{   0.000000f,   0.850651f,   0.525731f }, {  -0.147621f,   0.716567f,   0.681718f },
	{   0.147621f,   0.716567f,   0.681718f }, {   0.000000f,   0.525731f,   0.850651f },
	{   0.309017f,   0.500000f,   0.809017f }, {   0.525731f,   0.000000f,   0.850651f },
	{   0.295242f,   0.000000f,   0.955423f }, {   0.442863f,   0.238856f,   0.864188f },
	{   0.162460f,   0.262866f,   0.951056f }, {  -0.681718f,   0.147621f,   0.716567f },
	{  -0.809017f,   0.309017f,   0.500000f }, {  -0.587785f,   0.425325f,   0.688191f },
	{  -0.850651f,   0.525731f,   0.000000f }, {  -0.864188f,   0.442863f,   0.238856f },
	{  -0.716567f,   0.681718f,   0.147621f }, {  -0.688191f,   0.587785f,   0.425325f },
	{  -0.500000f,   0.809017f,   0.309017f }, {  -0.238856f,   0.864188f,   0.442863f },
	{  -0.425325f,   0.688191f,   0.587785f }, {  -0.716567f,   0.681718f,  -0.147621f },
	{  -0.500000f,   0.809017f,  -0.309017f }, {  -0.525731f,   0.850651f,   0.000000f },
	{   0.000000f,   0.850651f,  -0.525731f }, {  -0.238856f,   0.864188f,  -0.442863f },
	{   0.000000f,   0.955423f,  -0.295242f }, {  -0.262866f,   0.951056f,  -0.162460f },
	{   0.000000f,   1.000000f,   0.000000f }, {   0.000000f,   0.955423f,   0.295242f },
	{  -0.262866f,   0.951056f,   0.162460f }, {   0.238856f,   0.864188f,   0.442863f },
	{   0.262866f,   0.951056f,   0.162460f }, {   0.500000f,   0.809017f,   0.309017f },
	{   0.238856f,   0.864188f,  -0.442863f }, {   0.262866f,   0.951056f,  -0.162460f },
	{   0.500000f,   0.809017f,  -0.309017f }, {   0.850651f,   0.525731f,   0.000000f },
	{   0.716567f,   0.681718f,   0.147621f }, {   0.716567f,   0.681718f,  -0.147621f },
	{   0.525731f,   0.850651f,   0.000000f }, {   0.425325f,   0.688191f,   0.587785f },
	{   0.864188f,   0.442863f,   0.238856f }, {   0.688191f,   0.587785f,   0.425325f },
	{   0.809017f,   0.309017f,   0.500000f }, {   0.681718f,   0.147621f,   0.716567f },
	{   0.587785f,   0.425325f,   0.688191f }, {   0.955423f,   0.295242f,   0.000000f },
	{   1.000000f,   0.000000f,   0.000000f }, {   0.951056f,   0.162460f,   0.262866f },
	{   0.850651f,  -0.525731f,   0.000000f }, {   0.955423f,  -0.295242f,   0.000000f },
	{   0.864188f,  -0.442863f,   0.238856f }, {   0.951056f,  -0.162460f,   0.262866f },
	{   0.809017f,  -0.309017f,   0.500000f }, {   0.681718f,  -0.147621f,   0.716567f },
	{   0.850651f,   0.000000f,   0.525731f }, {   0.864188f,   0.442863f,  -0.238856f },
	{   0.809017f,   0.309017f,  -0.500000f }, {   0.951056f,   0.162460f,  -0.262866f },
	{   0.525731f,   0.000000f,  -0.850651f }, {   0.681718f,   0.147621f,  -0.716567f },
	{   0.681718f,  -0.147621f,  -0.716567f }, {   0.850651f,   0.000000f,  -0.525731f },
	{   0.809017f,  -0.309017f,  -0.500000f }, {   0.864188f,  -0.442863f,  -0.238856f },
	{   0.951056f,  -0.162460f,  -0.262866f }, {   0.147621f,   0.716567f,  -0.681718f },
	{   0.309017f,   0.500000f,  -0.809017f }, {   0.425325f,   0.688191f,  -0.587785f },
	{   0.442863f,   0.238856f,  -0.864188f }, {   0.587785f,   0.425325f,  -0.688191f },
	{   0.688191f,   0.587785f,  -0.425325f }, {  -0.147621f,   0.716567f,  -0.681718f },
	{  -0.309017f,   0.500000f,  -0.809017f }, {   0.000000f,   0.525731f,  -0.850651f },
	{  -0.525731f,   0.000000f,  -0.850651f }, {  -0.442863f,   0.238856f,  -0.864188f },
	{  -0.295242f,   0.000000f,  -0.955423f }, {  -0.162460f,   0.262866f,  -0.951056f },
	{   0.000000f,   0.000000f,  -1.000000f }, {   0.295242f,   0.000000f,  -0.955423f },
	{   0.162460f,   0.262866f,  -0.951056f }, {  -0.442863f,  -0.238856f,  -0.864188f },
	{  -0.309017f,  -0.500000f,  -0.809017f }, {  -0.162460f,  -0.262866f,  -0.951056f },
	{   0.000000f,  -0.850651f,  -0.525731f }, {  -0.147621f,  -0.716567f,  -0.681718f },
	{   0.147621f,  -0.716567f,  -0.681718f }, {   0.000000f,  -0.525731f,  -0.850651f },
	{   0.309017f,  -0.500000f,  -0.809017f }, {   0.442863f,  -0.238856f,  -0.864188f },
	{   0.162460f,  -0.262866f,  -0.951056f }, {   0.238856f,  -0.864188f,  -0.442863f },
	{   0.500000f,  -0.809017f,  -0.309017f }, {   0.425325f,  -0.688191f,  -0.587785f },
	{   0.716567f,  -0.681718f,  -0.147621f }, {   0.688191f,  -0.587785f,  -0.425325f },
	{   0.587785f,  -0.425325f,  -0.688191f }, {   0.000000f,  -0.955423f,  -0.295242f },
	{   0.000000f,  -1.000000f,   0.000000f }, {   0.262866f,  -0.951056f,  -0.162460f },
	{   0.000000f,  -0.850651f,   0.525731f }, {   0.000000f,  -0.955423f,   0.295242f },
	{   0.238856f,  -0.864188f,   0.442863f }, {   0.262866f,  -0.951056f,   0.162460f },
	{   0.500000f,  -0.809017f,   0.309017f }, {   0.716567f,  -0.681718f,   0.147621f },
	{   0.525731f,  -0.850651f,   0.000000f }, {  -0.238856f,  -0.864188f,  -0.442863f },
	{  -0.500000f,  -0.809017f,  -0.309017f }, {  -0.262866f,  -0.951056f,  -0.162460f },
	{  -0.850651f,  -0.525731f,   0.000000f }, {  -0.716567f,  -0.681718f,  -0.147621f },
	{  -0.716567f,  -0.681718f,   0.147621f }, {  -0.525731f,  -0.850651f,   0.000000f },
	{  -0.500000f,  -0.809017f,   0.309017f }, {  -0.238856f,  -0.864188f,   0.442863f },
	{  -0.262866f,  -0.951056f,   0.162460f }, {  -0.864188f,  -0.442863f,   0.238856f },
	{  -0.809017f,  -0.309017f,   0.500000f }, {  -0.688191f,  -0.587785f,   0.425325f },
	{  -0.681718f,  -0.147621f,   0.716567f }, {  -0.442863f,  -0.238856f,   0.864188f },
	{  -0.587785f,  -0.425325f,   0.688191f }, {  -0.309017f,  -0.500000f,   0.809017f },
	{  -0.147621f,  -0.716567f,   0.681718f }, {  -0.425325f,  -0.688191f,   0.587785f },
	{  -0.162460f,  -0.262866f,   0.951056f }, {   0.442863f,  -0.238856f,   0.864188f },
	{   0.162460f,  -0.262866f,   0.951056f }, {   0.309017f,  -0.500000f,   0.809017f },
	{   0.147621f,  -0.716567f,   0.681718f }, {   0.000000f,  -0.525731f,   0.850651f },
	{   0.425325f,  -0.688191f,   0.587785f }, {   0.587785f,  -0.425325f,   0.688191f },
	{   0.688191f,  -0.587785f,   0.425325f }, {  -0.955423f,   0.295242f,   0.000000f },
	{  -0.951056f,   0.162460f,   0.262866f }, {  -1.000000f,   0.000000f,   0.000000f },
	{  -0.850651f,   0.000000f,   0.525731f }, {  -0.955423f,  -0.295242f,   0.000000f },
	{  -0.951056f,  -0.162460f,   0.262866f }, {  -0.864188f,   0.442863f,  -0.238856f },
	{  -0.951056f,   0.162460f,  -0.262866f }, {  -0.809017f,   0.309017f,  -0.500000f },
	{  -0.864188f,  -0.442863f,  -0.238856f }, {  -0.951056f,  -0.162460f,  -0.262866f },
	{  -0.809017f,  -0.309017f,  -0.500000f }, {  -0.681718f,   0.147621f,  -0.716567f },
	{  -0.681718f,  -0.147621f,  -0.716567f }, {  -0.850651f,   0.000000f,  -0.525731f },
	{  -0.688191f,   0.587785f,  -0.425325f }, {  -0.587785f,   0.425325f,  -0.688191f },
	{  -0.425325f,   0.688191f,  -0.587785f }, {  -0.425325f,  -0.688191f,  -0.587785f },
	{  -0.587785f,  -0.425325f,  -0.688191f }, {  -0.688191f,  -0.587785f,  -0.425325f }
};

int com_randSeed = 0x89ABCDEF;

void RotatePointAroundVector( vec3_t dst, const vec3_t dir, const vec3_t point, float degrees );
float AngleNormalize180( float angle );
#line 148
float random( void )
{
	return (float)rand() / 32768.0f;
}

float crandom( void )
{
	return 2.0f * random() - 1.0f;
}


void GaussianRandom( float *f0, float *f1 )
{
	float x, y;
	float w;

	assert( f0 );
	assert( f1 );
	do
	{
		x = crandom();
		y = crandom();
		w = x * x + y * y;
	}
	while ( w > 1.0f );
	w = I_sqrt( -2.0f * log( w ) / w );
	*f0 = x * w;
	*f1 = y * w;
}

void PointInCircleFromUniformDeviates( float radiusDeviate, float yawDeviate, vec2_t point )
{
	float radius;
	float s, c;

	radius = I_sqrt( radiusDeviate );
	FastSinCos( yawDeviate * (2.0f * M_PI), &s, &c );
	point[0] = radius * c;
	point[1] = radius * s;
}

void PointOnSphereFromUniformDeviates( float zDeviate, float yawDeviate, vec3_t point )
{
	float z;
	float radius;
	float s, c;

	z = 2.0f * zDeviate - 1.0f;
	radius = I_sqrt( 1.0f - z * z );
	FastSinCos( yawDeviate * (2.0f * M_PI), &s, &c );
	point[0] = radius * c;
	point[1] = radius * s;
	point[2] = z;
}

void PointOnHemisphereFromUniformDeviates( float zDeviate, float yawDeviate, vec3_t point )
{
	float radius;
	float s, c;

	radius = I_sqrt( 1.0f - zDeviate * zDeviate );
	FastSinCos( yawDeviate * (2.0f * M_PI), &s, &c );
	point[2] = zDeviate;
	point[0] = radius * c;
	point[1] = radius * s;
}

#line 237
void UniformPointsInCircle( int pointCount, void *points, int stride )
{
	float deltaDeviate;
	float radiusDeviate;
	float radius;
	float c, s, oldS;
	float *point;
	int pointIndex;

	assert( points );
	assert( stride >= sizeof( vec2_t ) );
	deltaDeviate = 1.0f / pointCount;
	c = 1.0f;
	s = 0.0f;
	radiusDeviate = deltaDeviate * 0.5f;
	point = (float *)points;
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		radius = I_sqrt( radiusDeviate );
		oldS = s;
		point[0] = radius * c;
		point[1] = radius * s;
		point = (float *)((byte *)point + stride);
		radiusDeviate += deltaDeviate;
		s = s * -0.73736888f - c * 0.67549032f;
		c = c * -0.73736888f - oldS * -0.67549032f;
	}
}

#line 275
void UniformPointsOnHemisphere( int pointCount, void *points, int stride )
{
	float deltaDeviate;
	float zDeviate;
	float radius;
	float c, s, oldS;
	float *point;
	int pointIndex;

	assert( points );
	assert( stride >= sizeof( vec3_t ) );
	deltaDeviate = 1.0f / pointCount;
	zDeviate = deltaDeviate * 0.5f;
	s = 0.0f;
	c = 1.0f;
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		radius = I_sqrt( 1.0f - zDeviate * zDeviate );
		point = (float *)points;
		point[0] = radius * c;
		point[1] = radius * s;
		point[2] = zDeviate;
		points = (byte *)points + stride;
		zDeviate += deltaDeviate;
		oldS = s;
		s = s * -0.73736888f - c * 0.67549032f;
		c = c * -0.73736888f - oldS * -0.67549032f;
	}
}

#line 314
void UniformPointsOnSphere( int pointCount, void *points, int stride )
{
	float deltaDeviate;
	float zDeviate;
	float z;
	float radius;
	float c, s, oldS;
	float *point;
	int pointIndex;

	assert( points );
	assert( stride >= sizeof( vec3_t ) );
	deltaDeviate = 1.0f / pointCount;
	zDeviate = deltaDeviate * 0.5f;
	s = 0.0f;
	c = 1.0f;
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		z = 2.0f * zDeviate - 1.0f;
		radius = I_sqrt( 1.0f - z * z );
		point = (float *)points;
		point[0] = radius * c;
		point[1] = radius * s;
		point[2] = z;
		points = (byte *)points + stride;
		zDeviate += deltaDeviate;
		oldS = s;
		s = s * -0.73736888f - c * 0.67549032f;
		c = c * -0.73736888f - oldS * -0.67549032f;
	}
}

float LinearTrack( float tgt, float cur, float rate, float deltaTime )
{
	float err;
	float step;

	err = tgt - cur;
	if ( err > 0 )
		step = rate * deltaTime;
	else
		step = -rate * deltaTime;
	if ( I_fabs( err ) > 0.001f )
	{
		if ( I_fabs( err ) < I_fabs( step ) )
			return tgt;
		return cur + step;
	}
	return tgt;
}

float LinearTrackAngle( float tgt, float cur, float rate, float deltaTime )
{
	float angle;

	while ( tgt - cur > 180.0f )
		tgt -= 360.0f;
	while ( tgt - cur < -180.0f )
		tgt += 360.0f;
	angle = LinearTrack( tgt, cur, rate, deltaTime );
	return AngleNormalize180( angle );
}

float DiffTrack( float tgt, float cur, float rate, float deltaTime )
{
	float err;
	float step;

	err = tgt - cur;
	step = err * rate * deltaTime;
	if ( I_fabs( err ) > 0.001f )
	{
		if ( I_fabs( err ) < I_fabs( step ) )
			return tgt;
		return cur + step;
	}
	return tgt;
}

float DiffTrackAngle( float tgt, float cur, float rate, float deltaTime )
{
	float angle;

	while ( tgt - cur > 180.0f )
		tgt -= 360.0f;
	while ( tgt - cur < -180.0f )
		tgt += 360.0f;
	angle = DiffTrack( tgt, cur, rate, deltaTime );
	return AngleNormalize180( angle );
}

#line 447
float GraphGetValueFromFraction( const int knotCount, const vec2_t *knots, const float fraction )
{
	int knotIndex;
	float adjustedFrac;
	float result;

	result = -1.0f;
	assert( knots );
	assertWithInt( knotCount >= 2, knotCount );
	assertWithFloat( fraction >= 0.0f && fraction <= 1.0f, fraction );

	for ( knotIndex = 1; knotIndex < knotCount; ++knotIndex )
	{
		if ( fraction <= knots[knotIndex][0] )
		{
			adjustedFrac = (fraction - knots[knotIndex - 1][0]) / (knots[knotIndex][0] - knots[knotIndex - 1][0]);

			assertWithFloat( adjustedFrac >= 0.0f && adjustedFrac <= 1.0f, adjustedFrac );
			assertWithFloat( knots[knotIndex - 1][1] >= 0.0f && knots[knotIndex - 1][1] <= 1.0f, knots[knotIndex - 1][1] );
			assertWithFloat( knots[knotIndex][1] >= 0.0f && knots[knotIndex][1] <= 1.0f, knots[knotIndex][1] );

			result = knots[knotIndex - 1][1] + adjustedFrac * (knots[knotIndex][1] - knots[knotIndex - 1][1]);
			break;
		}
	}

	assertWithFloat( result >= 0.0f && result <= 1.0f, result );
	return result;
}

byte DirToByte( vec3_t dir ) {
	byte i, best;
	float d, bestd;

	if ( !dir ) {
		return 0;
	}

	bestd = 0;
	best = 0;
	for ( i = 0 ; i < NUMVERTEXNORMALS ; i++ ) {
		d = Vec3Dot( dir, bytedirs[i] );
		if ( d > bestd ) {
			bestd = d;
			best = i;
		}
	}

	return best;
}

void ByteToDir( int b, vec3_t dir ) {
	if ( b < 0 || b >= NUMVERTEXNORMALS ) {
		Vec3Copy( vec3_origin, dir );
		return;
	}
	Vec3Copy( bytedirs[b], dir );
}

int Q_log2( int val ) {
	int answer;

	answer = 0;
	while ( ( val >>= 1 ) != 0 ) {
		answer++;
	}
	return answer;
}

float Q_acos( float c ) {
	float angle;

	angle = acos( c );
	if ( angle > M_PI ) {
		return M_PI;
	}
	if ( angle < -M_PI ) {
		return M_PI;
	}
	return angle;
}

signed char ClampChar( int i ) {
	if ( i < -128 ) {
		return -128;
	}
	if ( i > 127 ) {
		return 127;
	}
	return i;
}

signed short ClampShort( int i ) {
	if ( i < -32768 ) {
		return -32768;
	}
	if ( i > 32767 ) {
		return 32767;
	}
	return i;
}

int VecNCompareCustomEpsilon( const float *v0, const float *v1, float epsilon, int coordCount )
{
	int i;

	for ( i = 0; i < coordCount; i++ )
	{
		if ( (v0[i] - v1[i]) * (v0[i] - v1[i]) > epsilon * epsilon )
			return 0;
	}
	return 1;
}

float Vec3Distance( const vec3_t p1, const vec3_t p2 ) {
	vec3_t delta;

	Vec3Sub( p2, p1, delta );
	return Vec3Length( delta );
}

float Vec3DistanceSq( const vec3_t p1, const vec3_t p2 ) {
	vec3_t delta;

	Vec3Sub( p2, p1, delta );
	return delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2];
}

float Vec3DistanceSqToSegment( const vec3_t point, const vec3_t start, const vec3_t dir, float length )
{
	vec3_t delta;
	vec3_t closest;
	float dot;
	float distSq;

	Vec3Sub( point, start, delta );
	dot = Vec3Dot( delta, dir );
	dot = I_fclamp( dot, 0.0f, length );
	Vec3Mad( start, dot, dir, closest );
	distSq = Vec3DistanceSq( point, closest );
	return distSq;
}

float Vec2Distance( const vec2_t p1, const vec2_t p2 ) {
	float delta[2];

	Vec2Sub( p2, p1, delta );
	return Vec2Length( delta );
}

float Vec2DistanceSq( const vec2_t p1, const vec2_t p2 ) {
	float delta[2];

	delta[0] = p2[0] - p1[0];
	delta[1] = p2[1] - p1[1];
	return Vec2LengthSq( delta );
}

void Vec3Cross( const vec3_t v1, const vec3_t v2, vec3_t cross ) {
	cross[0] = v1[1]*v2[2] - v1[2]*v2[1];
	cross[1] = v1[2]*v2[0] - v1[0]*v2[2];
	cross[2] = v1[0]*v2[1] - v1[1]*v2[0];
}

#line 719
int Vec3MajorAxis( const vec3_t dir )
{
	vec3_t sq;
	int axis;

	assert( dir );
	Vec3Mul( dir, dir, sq );

#line 728
	if ( sq[1] > sq[0] )
		axis = 1;
	else
		axis = 0;
	if ( sq[2] > sq[axis] )
		axis = 2;
	return axis;
}

void Vec3ProjectionCoords( const vec3_t dir, int *xCoord, int *yCoord )
{
	vec3_t sq;

	Vec3Mul( dir, dir, sq );

#line 744
	if ( sq[2] >= sq[0] && sq[2] >= sq[1] )
	{
		if ( dir[2] > 0.0f )
		{
			*xCoord = 0;
			*yCoord = 1;
		}
		else
		{
			*xCoord = 1;
			*yCoord = 0;
		}
	}
	else if ( sq[1] >= sq[0] && sq[1] >= sq[2] )
	{
		if ( dir[1] > 0.0f )
		{
			*xCoord = 2;
			*yCoord = 0;
		}
		else
		{
			*xCoord = 0;
			*yCoord = 2;
		}
	}
	else
	{
		if ( dir[0] > 0.0f )
		{
			*xCoord = 1;
			*yCoord = 2;
		}
		else
		{
			*xCoord = 2;
			*yCoord = 1;
		}
	}
}

vec_t Vec3Normalize( vec3_t v ) {
	float length, ilength;

	length = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
	length = I_sqrt( length );

	if ( length ) {
		ilength = 1.0f / length;
		v[0] *= ilength;
		v[1] *= ilength;
		v[2] *= ilength;
	}
	return length;
}

float Vec2Normalize( float v[2] ) {
	float length, ilength;

	length = v[0] * v[0] + v[1] * v[1];
	length = I_sqrt( length );
	if ( length != 0.0f ) {
		ilength = 1.0f / length;
		v[0] *= ilength;
		v[1] *= ilength;
	}
	return length;
}

float Vec4Normalize( vec4_t v ) {
	float length, ilength;

	length = v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3];
	length = (float)sqrt( length );
	if ( length != 0.0f ) {
		ilength = 1.0f / length;
		v[0] *= ilength;
		v[1] *= ilength;
		v[2] *= ilength;
		v[3] *= ilength;
	}
	return length;
}

float Vec3NormalizeTo( const vec3_t v, vec3_t out ) {
	float length, ilength;

	length = Vec3Dot( v, v );
	length = I_sqrt( length );
	if ( length != 0.0f ) {
		ilength = 1.0f / length;
		Vec3Scale( v, ilength, out );
	} else {
		Vec3Clear( out );
	}
	return length;
}

float Vec2NormalizeTo( const vec2_t v, vec2_t out )
{
	float length;
	float ilength;

	length = I_sqrt( v[0] * v[0] + v[1] * v[1] );
	if ( length != 0.0f )
	{
		ilength = 1.0f / length;
		out[0] = v[0] * ilength;
		out[1] = v[1] * ilength;
	}
	else
	{
		Vec2Clear( out );
	}
	return length;
}

#line 866
void Vec3UnpackNormalized( unsigned int packed, vec3_t v )
{
	v[0] = (float)((int)(packed << 22) >> 22) * (1.0f / 511.0f);
	v[1] = (float)((int)(packed << 12) >> 22) * (1.0f / 511.0f);
	v[2] = (float)((int)(packed << 2) >> 22) * (1.0f / 511.0f);
}

float Vec3Max( const vec3_t v ) {
	float m;

	m = ( v[0] >= v[1] ) ? v[0] : v[1];
	return ( m >= v[2] ) ? m : v[2];
}

#line 955
void Vec3Rotate( const vec3_t in, const float matrix[3][3], vec3_t out )
{
	assert( in != out );
	out[0] = in[0] * matrix[0][0] + in[1] * matrix[0][1] + in[2] * matrix[0][2];
	out[1] = in[0] * matrix[1][0] + in[1] * matrix[1][1] + in[2] * matrix[1][2];
	out[2] = in[0] * matrix[2][0] + in[1] * matrix[2][1] + in[2] * matrix[2][2];
}


#line 861
unsigned int Vec3PackNormalized( const vec3_t v )
{
	return (FastRound( v[0] * 511.0f ) & 0x3FF) | ((FastRound( v[1] * 511.0f ) & 0x3FF) << 10) | ((FastRound( v[2] * 511.0f ) & 0x3FF) << 20);
}

#line 964
void Vec3RotateTranspose( const vec3_t in, const float matrix[3][3], vec3_t out )
{
	assert( in != out );
	out[0] = in[0] * matrix[0][0] + in[1] * matrix[1][0] + in[2] * matrix[2][0];
	out[1] = in[0] * matrix[0][1] + in[1] * matrix[1][1] + in[2] * matrix[2][1];
	out[2] = in[0] * matrix[0][2] + in[1] * matrix[1][2] + in[2] * matrix[2][2];
}

#line 980
void RotatePointAroundVector( vec3_t dst, const vec3_t dir, const vec3_t point, float degrees )
{
	float m[3][3];
	float im[3][3];
	float zrot[3][3];
	float tmpmat[3][3];
	float rot[3][3];
	int i;
	vec3_t vr, vup, vf;
	float rad;

	assert( dir[0] || dir[1] || dir[2] );

	vf[0] = dir[0];
	vf[1] = dir[1];
	vf[2] = dir[2];

	PerpendicularVector( dir, vr );
	Vec3Cross( vr, vf, vup );

	m[0][0] = vr[0];
	m[1][0] = vr[1];
	m[2][0] = vr[2];

	m[0][1] = vup[0];
	m[1][1] = vup[1];
	m[2][1] = vup[2];

	m[0][2] = vf[0];
	m[1][2] = vf[1];
	m[2][2] = vf[2];

	memcpy( im, m, sizeof( im ) );

	im[0][1] = m[1][0];
	im[0][2] = m[2][0];
	im[1][0] = m[0][1];
	im[1][2] = m[2][1];
	im[2][0] = m[0][2];
	im[2][1] = m[1][2];

	memset( zrot, 0, sizeof( zrot ) );
	zrot[0][0] = zrot[1][1] = zrot[2][2] = 1.0f;

	rad = DEG2RAD( degrees );

	assert( !IS_NAN(rad) );
	FastSinCos( rad, &zrot[0][1], &zrot[0][0] );

#line 1030
	assert( !IS_NAN(zrot[0][1]) );
	assert( !IS_NAN(zrot[0][0]) );
	zrot[1][0] = -zrot[0][1];
	zrot[1][1] = zrot[0][0];

	MatrixMultiply( m, zrot, tmpmat );
	MatrixMultiply( tmpmat, im, rot );

	for ( i = 0; i < 3; i++ )
	{
		dst[i] = rot[i][0] * point[0] + rot[i][1] * point[1] + rot[i][2] * point[2];
	}
}

void RotateAroundDirection( vec3_t axis[3], float yaw ) {
	PerpendicularVector( axis[0], axis[1] );

	if ( yaw ) {
		vec3_t temp;

		Vec3Copy( axis[1], temp );
		RotatePointAroundVector( axis[1], axis[0], temp, yaw );
	}

	Vec3Cross( axis[0], axis[1], axis[2] );
}

void MakeNormalVectors( const vec3_t forward, vec3_t right, vec3_t up ) {
	float d;

	right[1] = -forward[0];
	right[2] = forward[1];
	right[0] = forward[2];
	d = Vec3Dot( right, forward );
	Vec3Mad( right, -d, forward, right );
	Vec3Normalize( right );
	Vec3Cross( right, forward, up );
}

float vectoyaw( const vec3_t vec ) {
	float yaw;

	if ( vec[1] == 0.0f && vec[0] == 0.0f ) {
		yaw = 0.0f;
	} else {
		yaw = atan2( vec[1], vec[0] ) * 180.0f / M_PI;
		if ( yaw < 0.0f ) {
			yaw += 360.0f;
		}
	}
	return yaw;
}

#line 1125
float vectosignedyaw( const vec3_t vec )
{
	float yaw;

	if ( vec[1] == 0.0f && vec[0] == 0.0f )
		yaw = 0.0f;
	else
		yaw = atan2( vec[1], vec[0] ) * 180.0f / M_PI;

	assert( yaw >= -180 );
	assert( yaw <= 180 );
	return yaw;
}

float vectopitch( const vec3_t vec ) {
	float forward, pitch;

	if ( vec[1] == 0.0f && vec[0] == 0.0f ) {
		if ( vec[2] > 0.0f ) {
			pitch = 270.0f;
		} else {
			pitch = 90.0f;
		}
	} else {
		forward = I_sqrt( vec[0] * vec[0] + vec[1] * vec[1] );
		pitch = atan2( vec[2], forward ) * -180.0f / M_PI;
		if ( pitch < 0.0f ) {
			pitch += 360.0f;
		}
	}
	return pitch;
}

float vectosignedpitch( const vec3_t vec ) {
	float forward, pitch;

	if ( vec[1] == 0.0f && vec[0] == 0.0f ) {
		if ( vec[2] > 0.0f ) {
			pitch = -90.0f;
		} else {
			pitch = 90.0f;
		}
	} else {
		forward = I_sqrt( vec[0] * vec[0] + vec[1] * vec[1] );
		pitch = atan2( vec[2], forward ) * -180.0f / M_PI;
	}
	return pitch;
}

void vectoangles( const vec3_t value, vec3_t angles ) {
	float forward, yaw, pitch;

	if ( value[1] == 0.0f && value[0] == 0.0f ) {
		yaw = 0.0f;
		pitch = ( value[2] > 0.0f ) ? 270.0f : 90.0f;
	} else {
		yaw = atan2( value[1], value[0] ) * 180.0f / M_PI;
		if ( yaw < 0.0f ) {
			yaw += 360.0f;
		}
		forward = I_sqrt( value[0] * value[0] + value[1] * value[1] );
		pitch = atan2( value[2], forward ) * -180.0f / M_PI;
		if ( pitch < 0.0f ) {
			pitch += 360.0f;
		}
	}
	angles[0] = pitch;
	angles[1] = yaw;
	angles[2] = 0.0f;
}

void vectosignedangles( const vec3_t value, vec3_t angles ) {
	float forward, yaw, pitch;

	if ( value[1] == 0.0f && value[0] == 0.0f ) {
		yaw = 0.0f;
		pitch = ( value[2] > 0.0f ) ? -90.0f : 90.0f;
	} else {
		yaw = atan2( value[1], value[0] ) * 180.0f / M_PI;
		forward = I_sqrt( value[0] * value[0] + value[1] * value[1] );
		pitch = atan2( value[2], forward ) * -180.0f / M_PI;
	}
	angles[0] = pitch;
	angles[1] = yaw;
	angles[2] = 0.0f;
}

void AngleVectors( const vec3_t angles, vec3_t forward, vec3_t right, vec3_t up ) {
	float angle;
	float sr, sp, sy, cr, cp, cy;

	angle = angles[1] * ( M_PI * 2 / 360 );
	FastSinCos( angle, &sy, &cy );

	angle = angles[0] * ( M_PI * 2 / 360 );
	FastSinCos( angle, &sp, &cp );

	if ( forward ) {
		forward[0] = cp * cy;
		forward[1] = cp * sy;
		forward[2] = -sp;
	}

	if ( !right && !up ) {
		return;
	}

	angle = angles[2] * ( M_PI * 2 / 360 );
	FastSinCos( angle, &sr, &cr );

	if ( right ) {
		right[0] = ( -1 * sr * sp * cy + -1 * cr * -sy );
		right[1] = ( -1 * sr * sp * sy + -1 * cr * cy );
		right[2] = -1 * sr * cp;
	}

	if ( up ) {
		up[0] = ( cr * sp * cy + -sr * -sy );
		up[1] = ( cr * sp * sy + -sr * cy );
		up[2] = cr * cp;
	}
}

void YawVectors( float yaw, vec3_t forward, vec3_t right ) {
	float angle, s, c;
	angle = yaw * ( M_PI * 2 / 360 );
	FastSinCos( angle, &s, &c );
	if ( forward ) {
		forward[0] = c;
		forward[1] = s;
		forward[2] = 0;
	}
	if ( right ) {
		right[0] = s;
		right[1] = -c;
		right[2] = 0;
	}
}

#line 1348
void PerpendicularVector( const vec3_t src, vec3_t dst )
{
	vec3_t srcSq;
	int axis;
	float scale;

	assertMsg( Vec3IsNormalized( src ), va( "%g %g %g", src[0], src[1], src[2] ) );

	Vec3Mul( src, src, srcSq );

#line 1359
	axis = srcSq[1] < srcSq[0];
	if ( srcSq[2] < srcSq[axis] )
		axis = 2;

	scale = -src[axis];
	Vec3Scale( src, scale, dst );
	dst[axis] += 1.0f;
	Vec3Normalize( dst );
}

#line 1369
void GetPerpendicularViewVector( const vec3_t a, const vec3_t origin,
						 const vec3_t b, vec3_t normal ) {
	vec3_t v1, v2;

	Vec3Sub( a, origin, v1 );
	Vec3Normalize( v1 );
	Vec3Sub( a, b, v2 );
	Vec3Normalize( v2 );
	Vec3Cross( v1, v2, normal );
	Vec3Normalize( normal );
}

#line 1381
void ProjectPointOntoVector( const vec3_t point, const vec3_t vStart, const vec3_t vEnd, vec3_t vProj )
{
	vec3_t pVec, vec;
	float dot;
	float lengthSq;

	Vec3Sub( vEnd, vStart, vec );
	Vec3Sub( point, vStart, pVec );
	dot = Vec3Dot( pVec, vec );
	lengthSq = Vec3LengthSq( vec );
	if ( lengthSq == 0.0f )
	{
		Vec3Copy( vStart, vProj );
	}
	else
	{
		Vec3Mad( vStart, dot / lengthSq, vec, vProj );
	}
}

#line 1441
float PointToLineDistSq( const vec3_t point, const vec3_t start, const vec3_t end )
{
	vec3_t dir, pVec, proj;
	float dot;
	float segDot;

	Vec3Sub( end, start, dir );
	Vec3Sub( point, start, pVec );
	dot = Vec3Dot( pVec, dir );
	segDot = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
	assert( segDot );
	segDot = -(dot / segDot);
	proj[0] = pVec[0] + dir[0] * segDot;
	proj[1] = pVec[1] + dir[1] * segDot;
	proj[2] = pVec[2] + dir[2] * segDot;
	return Vec3LengthSq( proj );
}

#line 1459
float PointToBoxDistSq( const vec3_t point, const vec3_t mins, const vec3_t maxs )
{
	float distSq;
	float delta;
	int axis;

	distSq = 0.0f;
	for ( axis = 0; axis < 3; axis++ )
	{
		delta = mins[axis] - point[axis];
		if ( delta > 0.0f )
		{
			distSq += delta * delta;
			continue;
		}
		delta = point[axis] - maxs[axis];
		if ( delta > 0.0f )
			distSq += delta * delta;
	}
	return distSq;
}

#line 1494
void MatrixIdentity33( float out[3][3] )
{
	assert( out );
	memset( out, 0, sizeof( float[3][3] ) );
	out[0][0] = 1.0f;
	out[1][1] = 1.0f;
	out[2][2] = 1.0f;
}


#line 1504
void MatrixIdentity44( float out[4][4] )
{
	assert( out );
	memcpy( out, identityMatrix44, sizeof( identityMatrix44 ) );
}

#line 1510
void MatrixSet44( float out[4][4], const vec3_t origin, const vec3_t axis[3], float scale )
{
	out[0][0] = scale * axis[0][0];
	out[0][1] = scale * axis[0][1];
	out[0][2] = scale * axis[0][2];
	out[0][3] = 0.0f;
	out[1][0] = scale * axis[1][0];
	out[1][1] = scale * axis[1][1];
	out[1][2] = scale * axis[1][2];
	out[1][3] = 0.0f;
	out[2][0] = scale * axis[2][0];
	out[2][1] = scale * axis[2][1];
	out[2][2] = scale * axis[2][2];
	out[2][3] = 0.0f;
	out[3][0] = origin[0];
	out[3][1] = origin[1];
	out[3][2] = origin[2];
	out[3][3] = 1.0f;
}


#line 1530
void MatrixMultiply(float in1[3][3], float in2[3][3], float out[3][3]) {
	out[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] +
				in1[0][2] * in2[2][0];
	out[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] +
				in1[0][2] * in2[2][1];
	out[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] +
				in1[0][2] * in2[2][2];
	out[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] +
				in1[1][2] * in2[2][0];
	out[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] +
				in1[1][2] * in2[2][1];
	out[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] +
				in1[1][2] * in2[2][2];
	out[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] +
				in1[2][2] * in2[2][0];
	out[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] +
				in1[2][2] * in2[2][1];
	out[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] +
				in1[2][2] * in2[2][2];
}

#line 1551
void MatrixMultiplyEquals( const float left[3][3], float inout[3][3] ) {
	vec3_t rows[2];

	rows[0][0] = left[0][0] * inout[0][0] + left[0][1] * inout[1][0] +
		left[0][2] * inout[2][0];
	rows[0][1] = left[0][0] * inout[0][1] + left[0][1] * inout[1][1] +
		left[0][2] * inout[2][1];
	rows[0][2] = left[0][0] * inout[0][2] + left[0][1] * inout[1][2] +
		left[0][2] * inout[2][2];
	rows[1][0] = left[1][0] * inout[0][0] + left[1][1] * inout[1][0] +
		left[1][2] * inout[2][0];
	rows[1][1] = left[1][0] * inout[0][1] + left[1][1] * inout[1][1] +
		left[1][2] * inout[2][1];
	rows[1][2] = left[1][0] * inout[0][2] + left[1][1] * inout[1][2] +
		left[1][2] * inout[2][2];
	inout[2][0] = left[2][0] * inout[0][0] + left[2][1] * inout[1][0] +
		left[2][2] * inout[2][0];
	inout[2][1] = left[2][0] * inout[0][1] + left[2][1] * inout[1][1] +
		left[2][2] * inout[2][1];
	inout[2][2] = left[2][0] * inout[0][2] + left[2][1] * inout[1][2] +
		left[2][2] * inout[2][2];
	Vec3Copy( rows[0], inout[0] );
	Vec3Copy( rows[1], inout[1] );
}

#line 1593
void MatrixMultiply34( const float in1[3][4], const float in2[3][4], float out[3][4] )
{
	assert( in1 != out );
	assert( in2 != out );
	out[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] + in1[0][2] * in2[2][0];
	out[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] + in1[0][2] * in2[2][1];
	out[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] + in1[0][2] * in2[2][2];
	out[0][3] = in1[0][0] * in2[0][3] + in1[0][1] * in2[1][3] + in1[0][2] * in2[2][3] + in1[0][3];
	out[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] + in1[1][2] * in2[2][0];
	out[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] + in1[1][2] * in2[2][1];
	out[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] + in1[1][2] * in2[2][2];
	out[1][3] = in1[1][0] * in2[0][3] + in1[1][1] * in2[1][3] + in1[1][2] * in2[2][3] + in1[1][3];
	out[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] + in1[2][2] * in2[2][0];
	out[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] + in1[2][2] * in2[2][1];
	out[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] + in1[2][2] * in2[2][2];
	out[2][3] = in1[2][0] * in2[0][3] + in1[2][1] * in2[1][3] + in1[2][2] * in2[2][3] + in1[2][3];
}

#line 1620
void MatrixMultiply43( const float in1[4][3], const float in2[4][3], float out[4][3] )
{
	assert( in1 != out );
	assert( in2 != out );
	out[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] + in1[0][2] * in2[2][0];
	out[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] + in1[1][2] * in2[2][0];
	out[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] + in1[2][2] * in2[2][0];
	out[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] + in1[0][2] * in2[2][1];
	out[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] + in1[1][2] * in2[2][1];
	out[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] + in1[2][2] * in2[2][1];
	out[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] + in1[0][2] * in2[2][2];
	out[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] + in1[1][2] * in2[2][2];
	out[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] + in1[2][2] * in2[2][2];
	out[3][0] = in1[3][0] * in2[0][0] + in1[3][1] * in2[1][0] + in1[3][2] * in2[2][0] + in2[3][0];
	out[3][1] = in1[3][0] * in2[0][1] + in1[3][1] * in2[1][1] + in1[3][2] * in2[2][1] + in2[3][1];
	out[3][2] = in1[3][0] * in2[0][2] + in1[3][1] * in2[1][2] + in1[3][2] * in2[2][2] + in2[3][2];
}

#line 1648
void MatrixMultiply44( const float in1[4][4], const float in2[4][4], float out[4][4] )
{
	assert( in1 != out );
	assert( in2 != out );
	out[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] + in1[0][2] * in2[2][0] + in1[0][3] * in2[3][0];
	out[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] + in1[0][2] * in2[2][1] + in1[0][3] * in2[3][1];
	out[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] + in1[0][2] * in2[2][2] + in1[0][3] * in2[3][2];
	out[0][3] = in1[0][0] * in2[0][3] + in1[0][1] * in2[1][3] + in1[0][2] * in2[2][3] + in1[0][3] * in2[3][3];
	out[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] + in1[1][2] * in2[2][0] + in1[1][3] * in2[3][0];
	out[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] + in1[1][2] * in2[2][1] + in1[1][3] * in2[3][1];
	out[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] + in1[1][2] * in2[2][2] + in1[1][3] * in2[3][2];
	out[1][3] = in1[1][0] * in2[0][3] + in1[1][1] * in2[1][3] + in1[1][2] * in2[2][3] + in1[1][3] * in2[3][3];
	out[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] + in1[2][2] * in2[2][0] + in1[2][3] * in2[3][0];
	out[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] + in1[2][2] * in2[2][1] + in1[2][3] * in2[3][1];
	out[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] + in1[2][2] * in2[2][2] + in1[2][3] * in2[3][2];
	out[2][3] = in1[2][0] * in2[0][3] + in1[2][1] * in2[1][3] + in1[2][2] * in2[2][3] + in1[2][3] * in2[3][3];
	out[3][0] = in1[3][0] * in2[0][0] + in1[3][1] * in2[1][0] + in1[3][2] * in2[2][0] + in1[3][3] * in2[3][0];
	out[3][1] = in1[3][0] * in2[0][1] + in1[3][1] * in2[1][1] + in1[3][2] * in2[2][1] + in1[3][3] * in2[3][1];
	out[3][2] = in1[3][0] * in2[0][2] + in1[3][1] * in2[1][2] + in1[3][2] * in2[2][2] + in1[3][3] * in2[3][2];
	out[3][3] = in1[3][0] * in2[0][3] + in1[3][1] * in2[1][3] + in1[3][2] * in2[2][3] + in1[3][3] * in2[3][3];
}

#line 1680
void MatrixTranspose( const float in[3][3], float out[3][3] )
{
	assert( in != out );
	out[0][0] = in[0][0];
	out[0][1] = in[1][0];
	out[0][2] = in[2][0];
	out[1][0] = in[0][1];
	out[1][1] = in[1][1];
	out[1][2] = in[2][1];
	out[2][0] = in[0][2];
	out[2][1] = in[1][2];
	out[2][2] = in[2][2];
}

#line 1696
void MatrixTranspose44( const float in[4][4], float out[4][4] )
{
	assert( in != out );
	out[0][0] = in[0][0];
	out[0][1] = in[1][0];
	out[0][2] = in[2][0];
	out[0][3] = in[3][0];
	out[1][0] = in[0][1];
	out[1][1] = in[1][1];
	out[1][2] = in[2][1];
	out[1][3] = in[3][1];
	out[2][0] = in[0][2];
	out[2][1] = in[1][2];
	out[2][2] = in[2][2];
	out[2][3] = in[3][2];
	out[3][0] = in[0][3];
	out[3][1] = in[1][3];
	out[3][2] = in[2][3];
	out[3][3] = in[3][3];
}

#line 1723
void MatrixInverse( const float in[3][3], float out[3][3] )
{
	float det;
	float invDet;

	assert( in != out );
	det = in[0][0] * (in[1][1] * in[2][2] - in[1][2] * in[2][1])
		- in[1][0] * (in[0][1] * in[2][2] - in[0][2] * in[2][1])
		+ in[2][0] * (in[0][1] * in[1][2] - in[0][2] * in[1][1]);
	assert( det );
	invDet = 1.0f / det;
	out[0][0] = (in[1][1] * in[2][2] - in[1][2] * in[2][1]) * invDet;
	out[0][1] = -(in[0][1] * in[2][2] - in[0][2] * in[2][1]) * invDet;
	out[0][2] = (in[0][1] * in[1][2] - in[0][2] * in[1][1]) * invDet;
	out[1][0] = -(in[1][0] * in[2][2] - in[1][2] * in[2][0]) * invDet;
	out[1][1] = (in[0][0] * in[2][2] - in[0][2] * in[2][0]) * invDet;
	out[1][2] = -(in[0][0] * in[1][2] - in[0][2] * in[1][0]) * invDet;
	out[2][0] = (in[1][0] * in[2][1] - in[1][1] * in[2][0]) * invDet;
	out[2][1] = -(in[0][0] * in[2][1] - in[0][1] * in[2][0]) * invDet;
	out[2][2] = (in[0][0] * in[1][1] - in[0][1] * in[1][0]) * invDet;
}

#line 1369
#line 1459
#line 1745
#line 1745
void MatrixInverseOrthogonal43( const float in[4][3], float out[4][3] )
{
	vec3_t origin;

	MatrixTranspose( in, out );
	Vec3Sub( vec3_origin, in[3], origin );
	MatrixTransformVector( origin, out, out[3] );
}

#line 1770
#include "../xanim/xanim_public.h"

#line 1369

#line 1402
#line 1459
#line 1772
void MatrixInverse44( const float *mat, float *dst )
{
	float tmp[12];
	float src[16];
	float det;
	int i;

	assert( mat != dst );

	// transpose matrix
	for ( i = 0; i < 4; i++ )
	{
		src[i] = mat[i * 4];
		src[i + 4] = mat[i * 4 + 1];
		src[i + 8] = mat[i * 4 + 2];
		src[i + 12] = mat[i * 4 + 3];
	}
	// calculate pairs for first 8 elements (cofactors)
	tmp[0] = src[10] * src[15];
	tmp[1] = src[11] * src[14];
	tmp[2] = src[9] * src[15];
	tmp[3] = src[11] * src[13];
	tmp[4] = src[9] * src[14];
	tmp[5] = src[10] * src[13];
	tmp[6] = src[8] * src[15];
	tmp[7] = src[11] * src[12];
	tmp[8] = src[8] * src[14];
	tmp[9] = src[10] * src[12];
	tmp[10] = src[8] * src[13];
	tmp[11] = src[9] * src[12];
	// calculate first 8 elements (cofactors)
	dst[0] = tmp[0] * src[5] + tmp[3] * src[6] + tmp[4] * src[7];
	dst[0] -= tmp[1] * src[5] + tmp[2] * src[6] + tmp[5] * src[7];
	dst[1] = tmp[1] * src[4] + tmp[6] * src[6] + tmp[9] * src[7];
	dst[1] -= tmp[0] * src[4] + tmp[7] * src[6] + tmp[8] * src[7];
	dst[2] = tmp[2] * src[4] + tmp[7] * src[5] + tmp[10] * src[7];
	dst[2] -= tmp[3] * src[4] + tmp[6] * src[5] + tmp[11] * src[7];
	dst[3] = tmp[5] * src[4] + tmp[8] * src[5] + tmp[11] * src[6];
	dst[3] -= tmp[4] * src[4] + tmp[9] * src[5] + tmp[10] * src[6];
	dst[4] = tmp[1] * src[1] + tmp[2] * src[2] + tmp[5] * src[3];
	dst[4] -= tmp[0] * src[1] + tmp[3] * src[2] + tmp[4] * src[3];
	dst[5] = tmp[0] * src[0] + tmp[7] * src[2] + tmp[8] * src[3];
	dst[5] -= tmp[1] * src[0] + tmp[6] * src[2] + tmp[9] * src[3];
	dst[6] = tmp[3] * src[0] + tmp[6] * src[1] + tmp[11] * src[3];
	dst[6] -= tmp[2] * src[0] + tmp[7] * src[1] + tmp[10] * src[3];
	dst[7] = tmp[4] * src[0] + tmp[9] * src[1] + tmp[10] * src[2];
	dst[7] -= tmp[5] * src[0] + tmp[8] * src[1] + tmp[11] * src[2];
	// calculate pairs for second 8 elements (cofactors)
	tmp[0] = src[2] * src[7];
	tmp[1] = src[3] * src[6];
	tmp[2] = src[1] * src[7];
	tmp[3] = src[3] * src[5];
	tmp[4] = src[1] * src[6];
	tmp[5] = src[2] * src[5];
	tmp[6] = src[0] * src[7];
	tmp[7] = src[3] * src[4];
	tmp[8] = src[0] * src[6];
	tmp[9] = src[2] * src[4];
	tmp[10] = src[0] * src[5];
	tmp[11] = src[1] * src[4];
	// calculate second 8 elements (cofactors)
	dst[8] = tmp[0] * src[13] + tmp[3] * src[14] + tmp[4] * src[15];
	dst[8] -= tmp[1] * src[13] + tmp[2] * src[14] + tmp[5] * src[15];
	dst[9] = tmp[1] * src[12] + tmp[6] * src[14] + tmp[9] * src[15];
	dst[9] -= tmp[0] * src[12] + tmp[7] * src[14] + tmp[8] * src[15];
	dst[10] = tmp[2] * src[12] + tmp[7] * src[13] + tmp[10] * src[15];
	dst[10] -= tmp[3] * src[12] + tmp[6] * src[13] + tmp[11] * src[15];
	dst[11] = tmp[5] * src[12] + tmp[8] * src[13] + tmp[11] * src[14];
	dst[11] -= tmp[4] * src[12] + tmp[9] * src[13] + tmp[10] * src[14];
	dst[12] = tmp[2] * src[10] + tmp[5] * src[11] + tmp[1] * src[9];
	dst[12] -= tmp[4] * src[11] + tmp[0] * src[9] + tmp[3] * src[10];
	dst[13] = tmp[8] * src[11] + tmp[0] * src[8] + tmp[7] * src[10];
	dst[13] -= tmp[6] * src[10] + tmp[9] * src[11] + tmp[1] * src[8];
	dst[14] = tmp[6] * src[9] + tmp[11] * src[11] + tmp[3] * src[8];
	dst[14] -= tmp[10] * src[11] + tmp[2] * src[8] + tmp[7] * src[9];
	dst[15] = tmp[10] * src[10] + tmp[4] * src[8] + tmp[9] * src[9];
	dst[15] -= tmp[8] * src[9] + tmp[11] * src[10] + tmp[5] * src[8];

	// calculate determinant
	det = src[0] * dst[0] + src[1] * dst[1] + src[2] * dst[2] + src[3] * dst[3];
	assert( det );

	// calculate matrix inverse
	det = 1.0f / det;
	for ( i = 0; i < 16; i++ )
		dst[i] *= det;
}

__inline void LocalMatrixTransformVectorQuatTrans( const vec3_t in, const DObjAnimMat *mat, vec3_t out )
{
	vec3_t axis[3];

	LocalConvertQuatToMat( mat, axis );
	out[0] = in[0] * axis[0][0] + in[1] * axis[1][0] + in[2] * axis[2][0] + mat->trans[0];
	out[1] = in[0] * axis[0][1] + in[1] * axis[1][1] + in[2] * axis[2][1] + mat->trans[1];
	out[2] = in[0] * axis[0][2] + in[1] * axis[1][2] + in[2] * axis[2][2] + mat->trans[2];
}

#line 1864
void MatrixTransformVector( const vec3_t in1, const float in2[3][3], vec3_t out )
{
	assert( in1 != out );
	out[0] = in1[0] * in2[0][0] + in1[1] * in2[1][0] + in1[2] * in2[2][0];
	out[1] = in1[0] * in2[0][1] + in1[1] * in2[1][1] + in1[2] * in2[2][1];
	out[2] = in1[0] * in2[0][2] + in1[1] * in2[1][2] + in1[2] * in2[2][2];
}

#line 1878
void MatrixTransformVector44( const vec4_t vec, const float mat[4][4], vec4_t out )
{
	assert( vec != out );
	out[0] = vec[0] * mat[0][0] + vec[1] * mat[1][0] + vec[2] * mat[2][0] + vec[3] * mat[3][0];
	out[1] = vec[0] * mat[0][1] + vec[1] * mat[1][1] + vec[2] * mat[2][1] + vec[3] * mat[3][1];
	out[2] = vec[0] * mat[0][2] + vec[1] * mat[1][2] + vec[2] * mat[2][2] + vec[3] * mat[3][2];
	out[3] = vec[0] * mat[0][3] + vec[1] * mat[1][3] + vec[2] * mat[2][3] + vec[3] * mat[3][3];
}

#line 1893
void MatrixTransposeTransformVector( const vec3_t in1, const float in2[3][3], vec3_t out )
{
	assert( in1 != out );
	out[0] = in1[0] * in2[0][0] + in1[1] * in2[0][1] + in1[2] * in2[0][2];
	out[1] = in1[0] * in2[1][0] + in1[1] * in2[1][1] + in1[2] * in2[1][2];
	out[2] = in1[0] * in2[2][0] + in1[1] * in2[2][1] + in1[2] * in2[2][2];
}

#line 1907
void MatrixTransformVector43( const vec3_t in1, const float in2[4][3], vec3_t out )
{
	assert( in1 != out );
	out[0] = in1[0] * in2[0][0] + in1[1] * in2[1][0] + in1[2] * in2[2][0] + in2[3][0];
	out[1] = in1[0] * in2[0][1] + in1[1] * in2[1][1] + in1[2] * in2[2][1] + in2[3][1];
	out[2] = in1[0] * in2[0][2] + in1[1] * in2[1][2] + in1[2] * in2[2][2] + in2[3][2];
}

#line 1921
void MatrixTransposeTransformVector43( const vec3_t in1, const float in2[4][3], vec3_t out )
{
	vec3_t temp;

	assert( in1 != out );
	Vec3Sub( in1, in2[3], temp );
	out[0] = temp[0] * in2[0][0] + temp[1] * in2[0][1] + temp[2] * in2[0][2];
	out[1] = temp[0] * in2[1][0] + temp[1] * in2[1][1] + temp[2] * in2[1][2];
	out[2] = temp[0] * in2[2][0] + temp[1] * in2[2][1] + temp[2] * in2[2][2];
}

void MatrixTransformVector43Equals( vec3_t v, const float matrix[4][3] ) {
	vec2_t transformed;

	transformed[0] = v[0] * matrix[0][0] + v[1] * matrix[1][0] +
		v[2] * matrix[2][0] + matrix[3][0];
	transformed[1] = v[0] * matrix[0][1] + v[1] * matrix[1][1] +
		v[2] * matrix[2][1] + matrix[3][1];
	v[2] = v[0] * matrix[0][2] + v[1] * matrix[1][2] +
		v[2] * matrix[2][2] + matrix[3][2];
	v[0] = transformed[0];
	v[1] = transformed[1];
}

void VectorAngleMultiply( vec3_t v, float degrees ) {
	float angle, s, c, x;
	angle = degrees * ( M_PI * 2 / 360 );
	FastSinCos( angle, &s, &c );
	x = c * v[0] - s * v[1];
	v[1] = s * v[0] + c * v[1];
	v[0] = x;
}

void QuatMultiply( const vec4_t a, const vec4_t b, vec4_t out ) {
	out[0] = a[0] * b[3] + a[3] * b[0] + a[2] * b[1] - a[1] * b[2];
	out[1] = a[1] * b[3] - a[2] * b[0] + a[3] * b[1] + a[0] * b[2];
	out[2] = a[2] * b[3] + a[1] * b[0] - a[0] * b[1] + a[3] * b[2];
	out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

void QuatInverse( const vec4_t in, vec4_t out ) {
	out[0] = -in[0];
	out[1] = -in[1];
	out[2] = -in[2];
	out[3] = in[3];
}

#line 2000
void QuatToAxis( const vec4_t quat, vec3_t axis[3] )
{
	float xx, xy, xz, xw;
	float yy, yz, yw;
	float zz, zw;
	float ww;
	float magSqr;
	float scale;
	float scaledX, scaledY;

	xx = quat[0] * quat[0];
	yy = quat[1] * quat[1];
	zz = quat[2] * quat[2];
	ww = quat[3] * quat[3];
	magSqr = ww + zz + yy + xx;
	assert( magSqr > 0.0f );
	scale = 2.0f / magSqr;
	xx *= scale;
	yy *= scale;
	zz *= scale;
	scaledX = scale * quat[0];
	xy = scaledX * quat[1];
	xz = scaledX * quat[2];
	xw = scaledX * quat[3];
	scaledY = scale * quat[1];
	yz = scaledY * quat[2];
	yw = scaledY * quat[3];
	zw = quat[2] * quat[3] * scale;

	axis[0][0] = 1.0f - (yy + zz);
	axis[0][1] = xy + zw;
	axis[0][2] = xz - yw;
	axis[1][0] = xy - zw;
	axis[1][1] = 1.0f - (xx + zz);
	axis[1][2] = yz + xw;
	axis[2][0] = xz + yw;
	axis[2][1] = yz - xw;
	axis[2][2] = 1.0f - (xx + yy);
}

float QuatEigenTrace( const vec4_t q ) {
	float xx, yy, zz, lengthSquared;

	xx = q[0] * q[0];
	yy = q[1] * q[1];
	zz = q[2] * q[2];
	lengthSquared = q[3] * q[3] + zz + yy + xx;
	if ( lengthSquared != 0.0f ) {
		lengthSquared = 1.0f / lengthSquared;
		xx *= lengthSquared;
		yy *= lengthSquared;
		zz *= lengthSquared;
		return zz + yy + xx;
	}
	return 0.0f;
}

float AngleEigenTrace( float degrees ) {
	double s = sin( degrees * ( M_PI / 180.0f ) );

	return (float)( s * s );
}

float QuatRatioEigenTrace( const vec4_t a, const vec4_t b ) {
	vec4_t conj, delta;

	QuatInverse( b, conj );
	QuatMultiply( a, conj, delta );
	return QuatEigenTrace( delta );
}

#line 2117
float RotationToYaw( const vec2_t rot )
{
	float xx;
	float r;
	float zz;
	float y;

	xx = rot[0] * rot[0];
	r = rot[1] * rot[1] + xx;
	assert( r );
	zz = 2.0f / r;
	y = rot[1] * rot[0] * zz;
	return atan2( y, 1.0f - zz * xx ) * (180.0f / M_PI);
}

void PitchToQuat( float degrees, vec4_t q ) {
	degrees = degrees * ( M_PI / 360.0f );
	q[0] = 0.0f;
	q[2] = 0.0f;
	FastSinCos( degrees, &q[1], &q[3] );
}

void YawToQuat( float degrees, vec4_t q ) {
	degrees = degrees * ( M_PI / 360.0f );
	q[0] = 0.0f;
	q[1] = 0.0f;
	FastSinCos( degrees, &q[2], &q[3] );
}

void RollToQuat( float degrees, vec4_t q ) {
	degrees = degrees * ( M_PI / 360.0f );
	q[1] = 0.0f;
	q[2] = 0.0f;
	FastSinCos( degrees, &q[0], &q[3] );
}

void AngleAxisToQuat( float angle, const vec3_t axis, vec4_t quat )
{
	float s;

	FastSinCos( angle * (M_PI / 360.0f), &s, &quat[3] );
	quat[0] = s * axis[0];
	quat[1] = s * axis[1];
	quat[2] = s * axis[2];
}

void MatrixRotationX( float mat[3][3], float angle )
{
	float c, s;

	FastSinCos( DEG2RAD( angle ), &s, &c );
	mat[0][0] = 1.0f;
	mat[0][1] = 0.0f;
	mat[0][2] = 0.0f;
	mat[1][0] = 0.0f;
	mat[1][1] = c;
	mat[1][2] = -s;
	mat[2][0] = 0.0f;
	mat[2][1] = s;
	mat[2][2] = c;
}

void MatrixRotationY( float mat[3][3], float angle )
{
	float c, s;

	FastSinCos( angle * (M_PI / 180.0f), &s, &c );
	mat[0][0] = c;
	mat[0][1] = 0.0f;
	mat[0][2] = s;
	mat[1][0] = 0.0f;
	mat[1][1] = 1.0f;
	mat[1][2] = 0.0f;
	mat[2][0] = -s;
	mat[2][1] = 0.0f;
	mat[2][2] = c;
}

void MatrixRotationZ( float mat[3][3], float angle )
{
	float c, s;

	FastSinCos( angle * (M_PI / 180.0f), &s, &c );
	mat[0][0] = c;
	mat[0][1] = -s;
	mat[0][2] = 0.0f;
	mat[1][0] = s;
	mat[1][1] = c;
	mat[1][2] = 0.0f;
	mat[2][0] = 0.0f;
	mat[2][1] = 0.0f;
	mat[2][2] = 1.0f;
}

#line 2264
void InfinitePerspectiveMatrix( float mtx[4][4], float tanHalfFovX, float tanHalfFovY, float zNear )
{
	assert( mtx );
	assert( zNear > 0 );
	memset( mtx, 0, sizeof( float[4][4] ) );
	mtx[0][0] = tan( (90.0f - tanHalfFovX * 0.5f) * (M_PI / 180.0f) ) * 0.99950027f;
	mtx[1][1] = tan( (90.0f - tanHalfFovY * 0.5f) * (M_PI / 180.0f) ) * 0.99950027f;
	mtx[2][2] = 0.99950027f;
	mtx[2][3] = 1.0f;
	mtx[3][2] = -zNear * 0.99950027f;
}

#line 2283
void OrthographicMatrix( float mtx[4][4], float width, float height, float depth )
{
	assert( mtx );
	assert( width != 0 );
	assert( height != 0 );
	assert( depth != 0 );
	memset( mtx, 0, sizeof( float[4][4] ) );
	mtx[0][0] = 2.0f / width;
	mtx[1][1] = 2.0f / height;
	mtx[2][2] = 0.5f / depth;
	mtx[3][2] = 0.5f;
	mtx[3][3] = 1.0f;
}

#line 2300
void MatrixForViewer( float mtx[4][4], const vec3_t origin, const vec3_t axis[3] )
{
	assert( mtx );
	assert( origin );
	assert( axis );
	mtx[0][0] = -axis[1][0];
	mtx[1][0] = -axis[1][1];
	mtx[2][0] = -axis[1][2];
	mtx[3][0] = -(origin[0] * mtx[0][0] + origin[1] * mtx[1][0] + origin[2] * mtx[2][0]);
	mtx[0][1] = axis[2][0];
	mtx[1][1] = axis[2][1];
	mtx[2][1] = axis[2][2];
	mtx[3][1] = -(origin[0] * mtx[0][1] + origin[1] * mtx[1][1] + origin[2] * mtx[2][1]);
	mtx[0][2] = axis[0][0];
	mtx[1][2] = axis[0][1];
	mtx[2][2] = axis[0][2];
	mtx[3][2] = -(origin[0] * mtx[0][2] + origin[1] * mtx[1][2] + origin[2] * mtx[2][2]);
	mtx[0][3] = 0.0f;
	mtx[1][3] = 0.0f;
	mtx[2][3] = 0.0f;
	mtx[3][3] = 1.0f;
}

unsigned ColorBytes3( float r, float g, float b ) {
	unsigned i;

	( (byte *)&i )[0] = r * 255;
	( (byte *)&i )[1] = g * 255;
	( (byte *)&i )[2] = b * 255;
	( (byte *)&i )[3] = 0xff;

	return i;
}

unsigned ColorBytes4( float r, float g, float b, float a ) {
	unsigned i;

	( (byte *)&i )[0] = r * 255;
	( (byte *)&i )[1] = g * 255;
	( (byte *)&i )[2] = b * 255;
	( (byte *)&i )[3] = a * 255;

	return i;
}

float NormalizeColor( const vec3_t in, vec3_t out ) {
	float max;

	max = in[0];
	if ( in[1] > max ) {
		max = in[1];
	}
	if ( in[2] > max ) {
		max = in[2];
	}
	if ( !max ) {
		Vec3Clear( out );
	} else {
		out[0] = in[0] / max;
		out[1] = in[1] / max;
		out[2] = in[2] / max;
	}
	return max;
}

float AngleMod( float a ) {
	return ( 360.0f / 65536 ) * ( (int)( a * ( 65536 / 360.0f ) ) & 65535 );
}

float LerpAngle( float from, float to, float frac ) {
	float a;

	a = to;
	if ( to - from > 180 ) {
		a -= 360;
	}
	if ( a - from < -180 ) {
		a += 360;
	}
	from = from + frac * ( a - from );
	return from;
}

float AngleSubtract( float a1, float a2 ) {
	float a;

	a = a1 - a2;
	while ( a > 180 ) {
		a -= 360;
	}
	while ( a < -180 ) {
		a += 360;
	}
	return a;
}

void AnglesSubtract( const vec3_t v1, const vec3_t v2, vec3_t v3 ) {
	v3[0] = AngleSubtract( v1[0], v2[0] );
	v3[1] = AngleSubtract( v1[1], v2[1] );
	v3[2] = AngleSubtract( v1[2], v2[2] );
}

float AngleNormalize360( float angle ) {
	return ( 360.0f / 65536 ) * ( (int)( angle * ( 65536 / 360.0f ) ) & 65535 );
}

float AngleNormalize180( float angle ) {
	float normalized;

	normalized = AngleNormalize360( angle );
	if ( normalized > 180.0f ) {
		normalized -= 360.0f;
	}
	return normalized;
}

float AngleNormalize360Accurate( float angle ) {
	if ( angle < 0.0f ) {
		do {
			angle += 360.0f;
		} while ( angle < 0.0f );
	} else {
		while ( angle >= 360.0f ) {
			angle -= 360.0f;
		}
	}
	return angle;
}

float AngleNormalize180Accurate( float angle ) {
	if ( angle <= -180.0f ) {
		do {
			angle += 360.0f;
		} while ( angle <= -180.0f );
	} else {
		while ( angle > 180.0f ) {
			angle -= 360.0f;
		}
	}
	return angle;
}

float AngleDelta( float angle1, float angle2 ) {
	return AngleNormalize180( angle1 - angle2 );
}

float RadiusFromBounds( const vec3_t mins, const vec3_t maxs ) {
	int i;
	vec3_t corner;
	float a, b;

	for ( i = 0; i < 3; i++ ) {
		a = fabs( mins[i] );
		b = fabs( maxs[i] );
		corner[i] = a > b ? a : b;
	}
	return sqrt( Vec3Dot( corner, corner ) );
}

float RadiusFromBounds2D( const vec2_t mins, const vec2_t maxs )
{
	int i;
	vec2_t corner;
	float a, b;

	for ( i = 0; i < 2; i++ )
	{
		a = fabs( mins[i] );
		b = fabs( maxs[i] );
		corner[i] = a > b ? a : b;
	}
	return sqrt( corner[0] * corner[0] + corner[1] * corner[1] );
}

void ExtendBounds( vec3_t mins, vec3_t maxs, const vec3_t offset )
{
	if ( offset[0] > 0.0f )
		maxs[0] += offset[0];
	else
		mins[0] += offset[0];
	if ( offset[1] > 0.0f )
		maxs[1] += offset[1];
	else
		mins[1] += offset[1];
	if ( offset[2] > 0.0f )
		maxs[2] += offset[2];
	else
		mins[2] += offset[2];
}

#line 2632
void ExpandBoundsToWidth( vec3_t mins, vec3_t maxs )
{
	vec3_t size;
	float width;
	float diff;

	assert( maxs[0] >= mins[0] );
	assert( maxs[1] >= mins[1] );
	assert( maxs[2] >= mins[2] );
	Vec3Sub( maxs, mins, size );
	width = I_fmax( size[0], size[1] );
	if ( width > size[2] )
	{
		diff = (width - size[2]) * 0.5f;
		mins[2] -= diff;
		maxs[2] += diff;
	}
}

#line 2655
void ShrinkBoundsToHeight( vec3_t mins, vec3_t maxs )
{
	vec3_t size;
	float diff;

	assert( maxs[0] >= mins[0] );
	assert( maxs[1] >= mins[1] );
	assert( maxs[2] >= mins[2] );
	Vec3Sub( maxs, mins, size );
	if ( size[0] > size[2] )
	{
		diff = (size[0] - size[2]) * 0.5f;
		mins[0] += diff;
		maxs[0] -= diff;
	}
	if ( size[1] > size[2] )
	{
		diff = (size[1] - size[2]) * 0.5f;
		mins[1] += diff;
		maxs[1] -= diff;
	}
}

void ClearBounds( vec3_t mins, vec3_t maxs )
{
	mins[0] = 131072.0f;
	mins[1] = 131072.0f;
	mins[2] = 131072.0f;
	maxs[0] = -131072.0f;
	maxs[1] = -131072.0f;
	maxs[2] = -131072.0f;
}

void ClearBounds2D( vec2_t mins, vec2_t maxs )
{
#line 2692
	Vec2Set( mins, 131072.0f, 131072.0f );
	Vec2Set( maxs, -131072.0f, -131072.0f );
}

void AddPointToBounds( const vec3_t v, vec3_t mins, vec3_t maxs ) {
	if ( v[0] < mins[0] ) {
		mins[0] = v[0];
	}
	if ( v[0] > maxs[0] ) {
		maxs[0] = v[0];
	}
	if ( v[1] < mins[1] ) {
		mins[1] = v[1];
	}
	if ( v[1] > maxs[1] ) {
		maxs[1] = v[1];
	}
	if ( v[2] < mins[2] ) {
		mins[2] = v[2];
	}
	if ( v[2] > maxs[2] ) {
		maxs[2] = v[2];
	}
}

void AddPointToBounds2D( const vec2_t v, vec2_t mins, vec2_t maxs )
{
	if ( v[0] < mins[0] )
		mins[0] = v[0];
	if ( v[0] > maxs[0] )
		maxs[0] = v[0];
	if ( v[1] < mins[1] )
		mins[1] = v[1];
	if ( v[1] > maxs[1] )
		maxs[1] = v[1];
}

int PointInBounds( const vec3_t v, const vec3_t mins, const vec3_t maxs )
{
	assert( v );
	assert( mins );
	assert( maxs );
	if ( v[0] < mins[0] || v[0] > maxs[0] )
		return 0;
	if ( v[1] < mins[1] || v[1] > maxs[1] )
		return 0;
	if ( v[2] < mins[2] || v[2] > maxs[2] )
		return 0;
	return 1;
}

#line 2745
int PointInBounds2D( const vec2_t v, const vec2_t mins, const vec2_t maxs )
{
	assert( v );
	assert( mins );
	assert( maxs );
	if ( v[0] < mins[0] || v[0] > maxs[0] )
		return 0;
	if ( v[1] < mins[1] || v[1] > maxs[1] )
		return 0;
	return 1;
}

int BoundsOverlap( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1 )
{
	if ( mins0[0] > maxs1[0] || mins1[0] > maxs0[0] )
		return 0;
	if ( mins0[1] > maxs1[1] || mins1[1] > maxs0[1] )
		return 0;
	if ( mins0[2] > maxs1[2] || mins1[2] > maxs0[2] )
		return 0;
	return 1;
}

int BoundsOverlap2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1 )
{
	if ( mins0[0] > maxs1[0] || mins1[0] > maxs0[0] )
		return 0;
	if ( mins0[1] > maxs1[1] || mins1[1] > maxs0[1] )
		return 0;
	return 1;
}

int BoundsOverlapEpsilon( const vec3_t mins0, const vec3_t maxs0, const vec3_t mins1, const vec3_t maxs1, float epsilon )
{
	if ( mins0[0] > maxs1[0] + epsilon || mins1[0] > maxs0[0] + epsilon )
		return 0;
	if ( mins0[1] > maxs1[1] + epsilon || mins1[1] > maxs0[1] + epsilon )
		return 0;
	if ( mins0[2] > maxs1[2] + epsilon || mins1[2] > maxs0[2] + epsilon )
		return 0;
	return 1;
}

int BoundsOverlapEpsilon2D( const vec2_t mins0, const vec2_t maxs0, const vec2_t mins1, const vec2_t maxs1, float epsilon )
{
	if ( mins0[0] > maxs1[0] + epsilon || mins1[0] > maxs0[0] + epsilon )
		return 0;
	if ( mins0[1] > maxs1[1] + epsilon || mins1[1] > maxs0[1] + epsilon )
		return 0;
	return 1;
}

void ExpandBounds( const vec3_t mins, const vec3_t maxs, vec3_t outMins, vec3_t outMaxs ) {
	int i;

	for ( i = 0; i < 3; i++ ) {
		if ( outMins[i] > mins[i] ) {
			outMins[i] = mins[i];
		}
		if ( outMaxs[i] < maxs[i] ) {
			outMaxs[i] = maxs[i];
		}
	}
}

void ExpandBounds2D( const vec2_t mins, const vec2_t maxs, vec2_t outMins, vec2_t outMaxs )
{
	if ( outMins[0] > mins[0] )
		outMins[0] = mins[0];
	if ( outMaxs[0] < maxs[0] )
		outMaxs[0] = maxs[0];
	if ( outMins[1] > mins[1] )
		outMins[1] = mins[1];
	if ( outMaxs[1] < maxs[1] )
		outMaxs[1] = maxs[1];
}

void GetRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] )
{
	int i, j;
	int offset;

	for ( i = 0; i < 3; i++ )
	{
		outBounds[0][i] = origin[i];
		outBounds[1][i] = origin[i];
		for ( j = 0; j < 3; j++ )
		{
			offset = FloatAsInt( &axis[j][i] ) < 0 ? sizeof( vec3_t ) : 0;
			outBounds[0][i] += ( (const float *)( (const char *)bounds + offset ) )[j] * axis[j][i];
			outBounds[1][i] += ( (const float *)( (const char *)bounds[1] - offset ) )[j] * axis[j][i];
		}
	}
}

void ExpandRotatedBounds( const vec3_t bounds[2], const vec3_t origin, const vec3_t axis[3], vec3_t outBounds[2] )
{
	vec3_t rotated[2];

	GetRotatedBounds( bounds, origin, axis, rotated );
	ExpandBounds( rotated[0], rotated[1], outBounds[0], outBounds[1] );
}

void AxisClear( vec3_t axis[3] ) {
	axis[0][0] = 1;
	axis[0][1] = 0;
	axis[0][2] = 0;
	axis[1][0] = 0;
	axis[1][1] = 1;
	axis[1][2] = 0;
	axis[2][0] = 0;
	axis[2][1] = 0;
	axis[2][2] = 1;
}

void AxisCopy( vec3_t in[3], vec3_t out[3] ) {
	Vec3Copy( in[0], out[0] );
	Vec3Copy( in[1], out[1] );
	Vec3Copy( in[2], out[2] );
}

#line 2902
void AxisTranspose( const vec3_t in[3], vec3_t out[3] )
{
	assert( in != out );
	out[0][0] = in[0][0];
	out[0][1] = in[1][0];
	out[0][2] = in[2][0];
	out[1][0] = in[0][1];
	out[1][1] = in[1][1];
	out[1][2] = in[2][1];
	out[2][0] = in[0][2];
	out[2][1] = in[1][2];
	out[2][2] = in[2][2];
}

void AxisTransformVector( const vec3_t axis[3], float x, float y, float z, vec3_t out )
{
	out[0] = x * axis[0][0] + y * axis[1][0] + z * axis[2][0];
	out[1] = x * axis[0][1] + y * axis[1][1] + z * axis[2][1];
	out[2] = x * axis[0][2] + y * axis[1][2] + z * axis[2][2];
}

void AnglesToAxis( const vec3_t angles, vec3_t axis[3] ) {
	vec3_t right;

	AngleVectors( angles, axis[0], right, axis[2] );
	Vec3Sub( vec3_origin, right, axis[1] );
}

void YawToAxis( float yaw, vec3_t axis[3] ) {
	vec3_t right;

	YawVectors( yaw, axis[0], right );
	axis[2][0] = 0;
	axis[2][1] = 0;
	axis[2][2] = 1;
	Vec3Sub( vec3_origin, right, axis[1] );
}

void AxisToAngles( const vec3_t axis[3], vec3_t angles ) {
	vec3_t right;
	float angle, s, c, t, roll;

	// first get the pitch and yaw from the forward vector
	vectoangles( axis[0], angles );

	// now get the roll from the right vector, reverse-rotated by yaw then pitch
	Vec3Copy( axis[1], right );

	angle = DEG2RAD( -angles[1] );
	FastSinCos( angle, &s, &c );
	t        = c * right[0] - s * right[1];
	right[1] = c * right[1] + s * right[0];

	angle = DEG2RAD( -angles[0] );
	FastSinCos( angle, &s, &c );
	right[0] = t * c + s * right[2];
	right[2] = c * right[2] - t * s;

	roll = vectosignedpitch( right );
	if ( right[1] < 0.0f ) {
		angles[2] = ( roll < 0.0f ? 180.0f : -180.0f ) + roll;
	} else {
		angles[2] = -roll;
	}
}

void AxisToSignedAngles( const vec3_t axis[3], vec3_t angles ) {
	vec3_t right;
	float angle, s, c, t, roll;

	// first get the pitch and yaw from the forward vector
	vectosignedangles( axis[0], angles );

	// now get the roll from the right vector, reverse-rotated by yaw then pitch
	Vec3Copy( axis[1], right );

	angle = DEG2RAD( -angles[1] );
	FastSinCos( angle, &s, &c );
	t        = c * right[0] - s * right[1];
	right[1] = c * right[1] + s * right[0];

	angle = DEG2RAD( -angles[0] );
	FastSinCos( angle, &s, &c );
	right[0] = t * c + s * right[2];
	right[2] = c * right[2] - t * s;

	roll = vectosignedpitch( right );
	if ( right[1] < 0.0f ) {
		angles[2] = ( roll < 0.0f ? 180.0f : -180.0f ) + roll;
	} else {
		angles[2] = -roll;
	}
}

int IntersectPlanes( const float *plane[3], vec3_t xyz )
{
	double t[3];
	double determinant;

	t[0] = plane[0][0] * (plane[1][1] * plane[2][2] - plane[2][1] * plane[1][2]);
	t[1] = plane[1][0] * (plane[2][1] * plane[0][2] - plane[0][1] * plane[2][2]);
	t[2] = plane[2][0] * (plane[0][1] * plane[1][2] - plane[1][1] * plane[0][2]);
	determinant = t[2] + t[1] + t[0];
	if ( fabs( determinant ) < 0.001f )
		return 0;
	determinant = 1.0 / determinant;
	t[0] = plane[0][3] * (plane[1][1] * plane[2][2] - plane[2][1] * plane[1][2]);
	t[1] = plane[1][3] * (plane[2][1] * plane[0][2] - plane[0][1] * plane[2][2]);
	t[2] = plane[2][3] * (plane[0][1] * plane[1][2] - plane[1][1] * plane[0][2]);
	xyz[0] = (t[2] + t[1] + t[0]) * determinant;
	t[0] = plane[0][3] * (plane[1][2] * plane[2][0] - plane[2][2] * plane[1][0]);
	t[1] = plane[1][3] * (plane[2][2] * plane[0][0] - plane[0][2] * plane[2][0]);
	t[2] = plane[2][3] * (plane[0][2] * plane[1][0] - plane[1][2] * plane[0][0]);
	xyz[1] = (t[2] + t[1] + t[0]) * determinant;
	t[0] = plane[0][3] * (plane[1][0] * plane[2][1] - plane[2][0] * plane[1][1]);
	t[1] = plane[1][3] * (plane[2][0] * plane[0][1] - plane[0][0] * plane[2][1]);
	t[2] = plane[2][3] * (plane[0][0] * plane[1][1] - plane[1][0] * plane[0][1]);
	xyz[2] = (t[2] + t[1] + t[0]) * determinant;
	return 1;
}

void SnapPointToIntersectingPlanes( const float *planes[3], vec3_t xyz, float snapGrid, float snapEpsilon )
{
	int axis;
	int planeIndex;
	vec3_t snapped;
	float baseError;
	float snapError;
	float maxBaseError;
	float maxSnapError;
	float rounded;

	for ( axis = 0; axis < 3; axis++ )
	{
		rounded = FastRound( xyz[axis] / snapGrid ) * snapGrid;
		if ( I_fabs( rounded - xyz[axis] ) < snapEpsilon )
			snapped[axis] = rounded;
		else
			snapped[axis] = xyz[axis];
	}

	if ( snapped[0] == xyz[0] && snapped[1] == xyz[1] && snapped[2] == xyz[2] )
		return;

	maxSnapError = 0.0f;
	maxBaseError = snapEpsilon;
	for ( planeIndex = 0; planeIndex < 3; planeIndex++ )
	{
		snapError = I_fabs( Vec3Dot( planes[planeIndex], snapped ) - planes[planeIndex][3] );
		if ( maxSnapError < snapError )
			maxSnapError = snapError;
		baseError = I_fabs( Vec3Dot( planes[planeIndex], snapped ) - planes[planeIndex][3] );
		if ( maxBaseError < baseError )
			maxBaseError = baseError;
	}

	if ( maxSnapError < maxBaseError )
		Vec3Copy( snapped, xyz );
}

void SnapPointToPlanes( const float (*planes)[4], int planeCount, vec3_t xyz, float snapGrid, float snapEpsilon )
{
	int axis;
	int planeIndex;
	vec3_t snapped;
	float dist;
	float baseError;
	float snapError;
	float maxBaseError;
	float maxSnapError;
	float rounded;

	for ( planeIndex = 0; planeIndex < planeCount; planeIndex++ )
	{
		dist = Vec3Dot( planes[planeIndex], xyz ) - planes[planeIndex][3];
		if ( dist <= snapEpsilon && -snapEpsilon <= dist )
			Vec3Mad( xyz, -dist, planes[planeIndex], xyz );
	}

	for ( axis = 0; axis < 3; axis++ )
	{
		rounded = FastRound( xyz[axis] / snapGrid ) * snapGrid;
		if ( I_fabs( rounded - xyz[axis] ) < snapEpsilon )
			snapped[axis] = rounded;
		else
			snapped[axis] = xyz[axis];
	}

	if ( Vec3Compare( snapped, xyz ) )
		return;

	maxSnapError = 0.0f;
	maxBaseError = snapEpsilon;
	for ( planeIndex = 0; planeIndex < planeCount; planeIndex++ )
	{
		snapError = I_fabs( Vec3Dot( planes[planeIndex], snapped ) - planes[planeIndex][3] );
		if ( maxSnapError < snapError )
			maxSnapError = snapError;
		baseError = I_fabs( Vec3Dot( planes[planeIndex], snapped ) - planes[planeIndex][3] );
		if ( maxBaseError < baseError )
			maxBaseError = baseError;
	}

	if ( maxSnapError < maxBaseError )
		Vec3Copy( snapped, xyz );
}

int WindingContainsCoplanarPoint( const vec3_t *points, int pointCount, const vec3_t normal, const vec3_t pt )
{
	int xCoord, yCoord;
	int pointIndex;
	int prevIndex;
	vec2_t edge;
	vec2_t delta;
	float dot;

	Vec3ProjectionCoords( normal, &xCoord, &yCoord );
	prevIndex = pointCount - 1;
	for ( pointIndex = 0; pointIndex < pointCount; pointIndex++ )
	{
		edge[0] = points[pointIndex][yCoord] - points[prevIndex][yCoord];
		edge[1] = points[prevIndex][xCoord] - points[pointIndex][xCoord];
		delta[0] = pt[xCoord] - points[prevIndex][xCoord];
		delta[1] = pt[yCoord] - points[prevIndex][yCoord];
		dot = Vec2Dot( delta, edge );
		if ( dot < 0.0f )
			return 0;
		prevIndex = pointIndex;
	}
	return 1;
}

qboolean PlaneFromPoints( vec4_t plane, const vec3_t a, const vec3_t b, const vec3_t c ) {
	vec3_t d1, d2;

	Vec3Sub( b, a, d1 );
	Vec3Sub( c, a, d2 );
	Vec3Cross( d2, d1, plane );
	if ( Vec3Normalize( plane ) == 0 ) {
		return qfalse;
	}

	plane[3] = Vec3Dot( a, plane );
	return qtrue;
}

#line 3233
void ProjectPointOnPlane( const vec3_t p, const vec3_t normal, vec3_t dst )
{
	assertMsg( Vec3IsNormalized( normal ), va( "%g %g %g", normal[0], normal[1], normal[2] ) );
	Vec3Mad( p, -Vec3Dot( p, normal ), normal, dst );
}

void SetPlaneSignbits( cplane_t *out ) {
	byte bits;
	int j;

	bits = 0;
	for ( j = 0; j < 3; j++ ) {
		if ( out->normal[j] < 0 ) {
			bits |= 1 << j;
		}
	}
	out->signbits = bits;
}

#pragma warning( disable: 4035 )

#line 3399
__declspec( naked ) int BoxOnPlaneSide( vec3_t emins, vec3_t emaxs, struct cplane_s *p )
{
	static int bops_initialized;
	static int Ljmptab[8];

	__asm {

		push ebx
			
		cmp bops_initialized, 1
		je  initialized
		mov bops_initialized, 1
		
		mov Ljmptab[0*4], offset Lcase0
		mov Ljmptab[1*4], offset Lcase1
		mov Ljmptab[2*4], offset Lcase2
		mov Ljmptab[3*4], offset Lcase3
		mov Ljmptab[4*4], offset Lcase4
		mov Ljmptab[5*4], offset Lcase5
		mov Ljmptab[6*4], offset Lcase6
		mov Ljmptab[7*4], offset Lcase7
			
initialized:

		mov edx,dword ptr[4+12+esp]
		mov ecx,dword ptr[4+4+esp]
		xor eax,eax
		mov ebx,dword ptr[4+8+esp]
		mov al,byte ptr[17+edx]
		cmp al,8
		jae Lerror
		fld dword ptr[0+edx]
		fld st(0)
		jmp dword ptr[Ljmptab+eax*4]
Lcase0:
		fmul dword ptr[ebx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ebx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ebx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ecx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase1:
		fmul dword ptr[ecx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ebx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ebx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ecx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase2:
		fmul dword ptr[ebx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ecx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ebx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ecx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase3:
		fmul dword ptr[ecx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ecx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ebx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ecx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase4:
		fmul dword ptr[ebx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ebx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ecx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ebx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase5:
		fmul dword ptr[ecx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ebx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ecx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ebx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase6:
		fmul dword ptr[ebx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ecx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ecx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ecx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ebx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
		jmp LSetSides
Lcase7:
		fmul dword ptr[ecx]
		fld dword ptr[0+4+edx]
		fxch st(2)
		fmul dword ptr[ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[4+ecx]
		fld dword ptr[0+8+edx]
		fxch st(2)
		fmul dword ptr[4+ebx]
		fxch st(2)
		fld st(0)
		fmul dword ptr[8+ecx]
		fxch st(5)
		faddp st(3),st(0)
		fmul dword ptr[8+ebx]
		fxch st(1)
		faddp st(3),st(0)
		fxch st(3)
		faddp st(2),st(0)
LSetSides:
		faddp st(2),st(0)
		fcomp dword ptr[12+edx]
		xor ecx,ecx
		fnstsw ax
		fcomp dword ptr[12+edx]
		and ah,1
		xor ah,1
		add cl,ah
		fnstsw ax
		and ah,1
		add ah,ah
		add cl,ah
		pop ebx
		mov eax,ecx
		ret
Lerror:
		int 3
	}
	sanityCheckFail( "BoxOnPlaneSide: invalid signbits for plane" );
	__asm int 3
}
#pragma warning( default: 4035 )

#line 3639
int IsPosInsideArc( const vec3_t pos, float posRadius, const vec3_t arcOrigin, float arcRadius, float arcAngle0, float arcAngle1, float arcHalfHeight )
{
	vec3_t delta;
	float dist;
	float deltaRadius;
	float yaw;
	float angle;

	assert( pos );
	assert( arcOrigin );
	Vec3Sub( pos, arcOrigin, delta );
	dist = Vec2Normalize( delta );
	deltaRadius = dist - posRadius;
	if ( deltaRadius * deltaRadius > arcRadius * arcRadius )
		return 0;
	if ( pos[2] < arcOrigin[2] - arcHalfHeight || pos[2] > arcOrigin[2] + arcHalfHeight )
		return 0;
	yaw = vectoyaw( delta );
	angle = AngleNormalize360( yaw );
	if ( arcAngle0 < arcAngle1 )
		return angle < arcAngle1 && angle > arcAngle0;
	return angle < arcAngle1 || angle > arcAngle0;
}

int BoxDistSqrdExceeds( const vec3_t absmin, const vec3_t absmax, const vec3_t org, float fogOpaqueDistSqrd )
{
	vec3_t toBack;
	vec3_t toFront;
	float distSqrd;
	float backSqrd;
	float frontSqrd;
	float minSqrd;
	int i;

	distSqrd = 0.0f;
	Vec3Sub( absmin, org, toBack );
	Vec3Sub( absmax, org, toFront );
	for ( i = 0; i < 3; i++ )
	{
		if ( toFront[i] * toBack[i] <= 0.0f )
			continue;
		backSqrd = toBack[i] * toBack[i];
		frontSqrd = toFront[i] * toFront[i];
		minSqrd = frontSqrd < backSqrd ? frontSqrd : backSqrd;
		distSqrd += minSqrd;
	}
	return distSqrd > fogOpaqueDistSqrd;
}

vec_t Q_rint (vec_t in)
{
	return floor (in + 0.5f);
}

vec_t ColorNormalize( const vec3_t in, vec3_t out ) {
	float	max, scale;

	max = in[0];
	if (in[1] > max)
		max = in[1];
	if (in[2] > max)
		max = in[2];

	if (max == 0) {
		out[0] = out[1] = out[2] = 1.0;
		return 0;
	}

	scale = 1.0f / max;

	Vec3Scale(in, scale, out);

	return max;
}

void VectorRotateAngles( const vec3_t in, const vec3_t angles, vec3_t out ) {
	vec3_t v, r;
	int pair[3][2];
	double s, c;
	int i;

	Vec3Copy( in, v );
	Vec3Copy( v, r );
	pair[0][0] = 1; pair[0][1] = 2;
	pair[1][0] = 2; pair[1][1] = 0;
	pair[2][0] = 0; pair[2][1] = 1;

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( angles[i] != 0.0f ) {
			FastSinCosDouble( (angles[i] * M_PI / 180.0), &s, &c );

			r[pair[i][0]] = v[pair[i][0]] * c - v[pair[i][1]] * s;
			r[pair[i][1]] = v[pair[i][1]] * c + v[pair[i][0]] * s;
		}
		Vec3Copy( r, v );
	}

	Vec3Copy( r, out );
}

void VectorRotateAnglesAroundPoint( const vec3_t point, const vec3_t angles,
							   const vec3_t pivot, vec3_t out ) {
	vec3_t rel, res;

	Vec3Sub( point, pivot, rel );
	VectorRotateAngles( rel, angles, res );
	Vec3Add( res, pivot, out );
}

void VectorPolar( vec3_t out, float radius, float angle ) {
	float s1, c1, s2, c2;
	FastSinCos( angle, &s1, &c1 );
	FastSinCos( angle, &s2, &c2 );
	out[0] = c2 * c1 * radius;
	out[1] = c2 * s1 * radius;
	out[2] = s2 * radius;
}

#line 3841
float PitchForYawOnNormal( float fYaw, const vec3_t normal )
{
	vec3_t forward;
	vec3_t projected;

	assert( normal[0] || normal[1] || normal[2] );
	YawVectors( fYaw, forward, NULL );
	ProjectPointOnPlane( forward, normal, projected );
	return vectopitch( projected );
}

void Rand_Init( int seed ) {
	com_randSeed = seed;
}

float flrand( float lo, float hi ) {
	float value;

	com_randSeed = 214013 * com_randSeed + 2531011;
	value = (unsigned)com_randSeed >> 17;
	value = ( hi - lo ) * value / 32768.0f + lo;
	return value;
}

int irand( int lo, int hi ) {
	com_randSeed = 214013 * com_randSeed + 2531011;
	return ( (int)( (unsigned)com_randSeed >> 17 ) * ( hi - lo ) >> 15 ) + lo;
}

void MatrixTransformVectorQuatTrans( const vec3_t in, const DObjAnimMat *mat, vec3_t out )
{
	LocalMatrixTransformVectorQuatTrans( in, mat, out );
}

#line 3903
void ConvertMatToQuat( const vec3_t mat[3], vec4_t quat )
{
	float test[4][4];
	float testSizeSq;
	float bestSizeSq;
	float invSize;
	int best;
	int i;

	test[0][0] = mat[1][2] - mat[2][1];
	test[0][1] = mat[2][0] - mat[0][2];
	test[0][2] = mat[0][1] - mat[1][0];
	test[0][3] = mat[0][0] + mat[1][1] + mat[2][2] + 1.0f;

	test[1][0] = mat[0][0] - mat[1][1] - mat[2][2] + 1.0f;
	test[1][1] = mat[0][1] + mat[1][0];
	test[1][2] = mat[2][0] + mat[0][2];
	test[1][3] = test[0][0];

	test[2][0] = test[1][1];
	test[2][1] = mat[1][1] - mat[0][0] - mat[2][2] + 1.0f;
	test[2][2] = mat[2][1] + mat[1][2];
	test[2][3] = test[0][1];

	test[3][0] = test[1][2];
	test[3][1] = test[2][2];
	test[3][2] = mat[2][2] - mat[1][1] - mat[0][0] + 1.0f;
	test[3][3] = test[0][2];

	best = -1;
	bestSizeSq = 0.0f;
	for ( i = 0; i < 4; i++ )
	{
		testSizeSq = Vec4LengthSq( test[i] );
		if ( bestSizeSq >= testSizeSq )
			continue;
		bestSizeSq = testSizeSq;
		best = i;
	}

#line 3944
	assert( bestSizeSq );
	invSize = 1.0f / I_sqrt( bestSizeSq );
	Vec4Scale( test[best], invSize, quat );
}

#line 3951
void SinCosDeg( float angle, float *s, float *c )
{
	assert( s );
	assert( c );
	if ( angle < 0.0f )
		angle += 360.0f;
	if ( angle == 0.0f )
	{
		*c = 1.0f;
		*s = 0.0f;
	}
	else if ( angle == 90.0f )
	{
		*c = 0.0f;
		*s = 1.0f;
	}
	else if ( angle == 180.0f )
	{
		*c = -1.0f;
		*s = 0.0f;
	}
	else if ( angle == 270.0f )
	{
		*c = 0.0f;
		*s = -1.0f;
	}
	else
	{
		FastSinCos( angle * (M_PI / 180.0f), s, c );
	}
}

float FudgeFloat( float value, int fudge, int bits )
{
	int mask;
	int low;
	float result;

	mask = 1 << bits;
	result = value;
	low = *(int *)&result & (mask - 1);
	if ( low <= fudge )
		*(int *)&result -= low;
	else if ( mask - low <= fudge )
		*(int *)&result += mask - low;
	return result;
}

#line 4013
float SnapFloat( float value, float granularity, float epsilon )
{
	float snapped;
	float error;

	assertWithFloat( granularity > 0, granularity );
	assertWithFloat( epsilon > 0, epsilon );
	assertMsg( epsilon < 0.5f / granularity, va( "%g, %g", epsilon, granularity ) );
	value = FudgeFloat( value, 4, 12 );
	snapped = FastRound( value * granularity ) / granularity;
	error = I_fabs( snapped - value );
	if ( error <= epsilon )
		return snapped;
	return value;
}

#line 4053
int marker_com_math;
