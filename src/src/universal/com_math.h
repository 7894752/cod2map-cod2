/*
===========================================================================
Shared math (universal/com_math).

Inline vector helpers and the C-linkage math functions the tools call.


===========================================================================
*/

#ifndef __COM_MATH_H__
#define __COM_MATH_H__

#include "../../common/cmdlib.h"
#include "../../common/mathlib.h"

#define IS_NAN( x ) ( ( *(int *)&(x) & 0x7f800000 ) == 0x7f800000 )

__inline float I_fsel( float comparand, float valGE, float valLT )
{
	return comparand >= 0 ? valGE : valLT;
}

__inline int I_sel( int test, int a, int b )
{
	return test >= 0 ? a : b;
}

__inline float I_fabs( float val )
{
	return (float)fabs( val );
}

__inline float I_sqrt( float val )
{
	return (float)sqrt( val );
}

__inline float I_fmax( float x, float y )
{
	return I_fsel( x - y, x, y );
}

__inline float I_fmin( float x, float y )
{
	return I_fsel( y - x, x, y );
}

__inline int I_max( int x, int y )
{
	return I_sel( x - y, x, y );
}

__inline int I_min( int x, int y )
{
	return I_sel( y - x, x, y );
}

__inline float I_fclamp( float val, float min, float max )
{
	return I_fsel( min - val, min, I_fmin( max, val ) );
}

__inline int I_clamp( int val, int min, int max )
{
	return I_sel( min - val, min, I_min( max, val ) );
}

__inline float SQR( float a )
{
	return a * a;
}

__inline long ftol( float f )
{
	long i;
	double bias = 1.0 / (1 << 30);

	__asm
	{
		fld f
		fadd bias
		fistp i
	}
	return i;
}

__inline int FloatAsInt( const float *f )
{
	return *(const int *)f;
}

__inline float IntAsFloat( int i )
{
	return *(float *)&i;
}

#include "assertive.h"

#line 395
__inline const float ClampFloat( float value, float min, float max )
{
	assert( min < max );
	if ( value < min )
		return min;
	if ( value > max )
		return max;
	return value;
}

__inline void Vec2Copy( const vec2_t from, vec2_t to )
{
	to[0] = from[0];
	to[1] = from[1];
}

__inline void Vec2Add( const vec2_t a, const vec2_t b, vec2_t sum )
{
	sum[0] = a[0] + b[0];
	sum[1] = a[1] + b[1];
}

__inline void Vec2Sub( const vec2_t a, const vec2_t b, vec2_t diff )
{
	diff[0] = a[0] - b[0];
	diff[1] = a[1] - b[1];
}

__inline void Vec2Avg( const vec2_t a, const vec2_t b, vec2_t sum )
{
	sum[0] = (a[0] + b[0]) * 0.5f;
	sum[1] = (a[1] + b[1]) * 0.5f;
}

__inline void Vec2Lerp( const vec2_t start, const vec2_t end, float fraction, vec2_t result )
{
	result[0] = start[0] + fraction * (end[0] - start[0]);
	result[1] = start[1] + fraction * (end[1] - start[1]);
}

__inline void Vec2Scale( const vec2_t v, float scale, vec2_t result )
{
	result[0] = v[0] * scale;
	result[1] = v[1] * scale;
}

__inline void FastSinCos( float radians, float *sinOut, float *cosOut ) {
	__asm {
		push eax
		push ecx
		fld radians
		fsincos
		mov ecx, cosOut
		mov eax, sinOut
		fstp dword ptr [ecx]
		fstp dword ptr [eax]
		pop ecx
		pop eax
	}
}

__inline void FastSinCosDouble( double radians, double *sinOut, double *cosOut ) {
	__asm {
		push eax
		push ecx
		fld radians
		fsincos
		mov ecx, cosOut
		mov eax, sinOut
		fstp qword ptr [ecx]
		fstp qword ptr [eax]
		pop ecx
		pop eax
	}
}

#include "com_vector.h"

#ifdef __cplusplus

// Test the sign bit, including negative zero.
__inline const int FloatIsNegative( float value )
{
	return FloatAsInt( &value ) < 0;
}

// Return 1 or -1 according to the sign bit.
__inline const int FloatSign( float value )
{
	return 1 - 2 * FloatIsNegative( value );
}

#endif

#endif
