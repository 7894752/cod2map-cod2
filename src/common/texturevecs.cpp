#include "../src/universal/com_math.h"
#include "../src/universal/assertive.h"
#include "texturevecs.h"

#include <math.h>

static const vec3_t baseaxis[18] =
{
	{ 0, 0, 1 }, { 1, 0, 0 }, { 0, -1, 0 },		// floor
	{ 0, 0, -1 }, { 1, 0, 0 }, { 0, -1, 0 },	// ceiling
	{ 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 },		// west wall
	{ -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 },	// east wall
	{ 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 },		// south wall
	{ 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, -1 }		// north wall
};

void TextureAxisFromPlane( const vec3_t normal, vec3_t xv, vec3_t yv )
{
	int bestaxis;
	vec_t dot, best;
	int i;

	best = 0;
	bestaxis = 0;
	for ( i = 0; i < 6; i++ )
	{
		dot = Vec3Dot( normal, baseaxis[i * 3] );
		if ( dot > best )
		{
			best = dot;
			bestaxis = i;
		}
	}
	Vec3Copy( baseaxis[bestaxis * 3 + 1], xv );
	Vec3Copy( baseaxis[bestaxis * 3 + 2], yv );
}

#line 44
void TextureAxisFromNormal( const vec3_t normal, vec3_t xv, vec3_t yv, int *s, int *t )
{
	assert( normal );
	assert( xv );
	assert( yv );
	assert( s );
	assert( t );
	TextureAxisFromPlane( normal, xv, yv );
	if ( xv[0] )
		*s = 0;
	else if ( xv[1] )
		*s = 1;
	else
		*s = 2;
	if ( yv[0] )
		*t = 0;
	else if ( yv[1] )
		*t = 1;
	else
		*t = 2;
}

#line 77
void TextureVecsToQuakeParms( const vec3_t planeNormal, float planeDist, float mappingVecs[2][4], float scale[2],
	float shift[2], float *rotate, float *skew )
{
	vec3_t pvecs[2];
	int s, t, r;
	int i;
	float frac;

#line 84
	TextureAxisFromNormal( planeNormal, pvecs[0], pvecs[1], &s, &t );
	sanityCheckWithInt( s != t, s );
	r = 3 - s - t;

	sanityCheckWithFloat( pvecs[0][s] == 1 || pvecs[0][s] == -1, pvecs[0][s] );
	sanityCheckWithFloat( pvecs[0][t] == 0, pvecs[0][t] );
	sanityCheckWithFloat( pvecs[0][r] == 0, pvecs[0][r] );

	sanityCheckWithFloat( pvecs[1][s] == 0, pvecs[1][s] );
	sanityCheckWithFloat( pvecs[1][t] == 1 || pvecs[1][t] == -1, pvecs[1][t] );
	sanityCheckWithFloat( pvecs[1][r] == 0, pvecs[1][r] );

#line 97
	sanityCheck( planeNormal[r] != 0 );
	for ( i = 0; i < 2; i++ )
	{
		if ( mappingVecs[i][r] != 0 )
		{
			frac = mappingVecs[0][r] / planeNormal[r];
			Vec3Mad( mappingVecs[0], -frac, planeNormal, mappingVecs[0] );
			mappingVecs[0][3] += frac * planeDist;
		}
	}

	*skew = Vec3Dot( mappingVecs[0], mappingVecs[1] ) / Vec3LengthSq( mappingVecs[1] );
	*skew = SnapFloat( *skew, 1000.0f, 0.00001f );
	Vec3Mad( mappingVecs[0], -*skew, mappingVecs[1], mappingVecs[0] );

	scale[0] = 1.0f / I_sqrt( Vec3LengthSq( mappingVecs[0] ) );
	scale[1] = 1.0f / Vec3Length( mappingVecs[1] );
	if ( mappingVecs[1][t] * mappingVecs[0][s] * pvecs[0][s] * pvecs[1][t] < 0 )
		scale[1] = -scale[1];
	scale[0] = SnapFloat( scale[0], 8.0f, 0.001f );
	scale[1] = SnapFloat( scale[1], 8.0f, 0.001f );

	*rotate = atan2( mappingVecs[0][t] * pvecs[0][s], mappingVecs[0][s] * pvecs[0][s] ) * ( 180.0f / M_PI );
	*rotate = SnapFloat( *rotate, 4.0f, 0.005f );

	shift[0] = -( mappingVecs[0][3] * scale[0] );
	shift[1] = -( mappingVecs[1][3] * scale[1] );
	shift[0] = SnapFloat( shift[0], 8.0f, 0.001f );
	shift[1] = SnapFloat( shift[1], 8.0f, 0.001f );
}

#line 138
void QuakeTextureVecs( const vec3_t planeNormal, const float scale[2], const float shift[2], float rotate, float skew,
	float mappingVecs[2][4] )
{
	vec2_t texScale;
	vec3_t pvecs[2];
	int s, t, r;
	float sinv, cosv;
	float ns, nt;

	Vec2Copy( scale, texScale );
	if ( texScale[0] == 0 )
		texScale[0] = 128;
	if ( texScale[1] == 0 )
		texScale[1] = 128;
	TextureAxisFromNormal( planeNormal, pvecs[0], pvecs[1], &s, &t );
	sanityCheckWithInt( s != t, s );
	r = 3 - s - t;

	sanityCheckWithFloat( pvecs[0][s] == 1 || pvecs[0][s] == -1, pvecs[0][s] );
	sanityCheckWithFloat( pvecs[0][t] == 0, pvecs[0][t] );
	sanityCheckWithFloat( pvecs[0][r] == 0, pvecs[0][r] );

	sanityCheckWithFloat( pvecs[1][s] == 0, pvecs[1][s] );
	sanityCheckWithFloat( pvecs[1][t] == 1 || pvecs[1][t] == -1, pvecs[1][t] );
	sanityCheckWithFloat( pvecs[1][r] == 0, pvecs[1][r] );

	SinCosDeg( rotate, &sinv, &cosv );

	ns = 1.0f / texScale[0];
	mappingVecs[0][s] = cosv * ( ns * pvecs[0][s] );
	mappingVecs[0][t] = ( ns * pvecs[0][s] ) * sinv;
	mappingVecs[0][r] = 0;

	nt = 1.0f / texScale[1];
	mappingVecs[1][s] = -( sinv * ( nt * pvecs[1][t] ) );
	mappingVecs[1][t] = ( nt * pvecs[1][t] ) * cosv;
	mappingVecs[1][r] = 0;

	Vec3Mad( mappingVecs[0], skew, mappingVecs[1], mappingVecs[0] );
	mappingVecs[0][3] = -( ns * shift[0] );
	mappingVecs[1][3] = -( nt * shift[1] );
}
