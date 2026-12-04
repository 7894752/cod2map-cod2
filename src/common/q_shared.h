/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Foobar; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#ifndef Q3MAP_Q_SHARED_H
#define Q3MAP_Q_SHARED_H

#include "cmdlib.h"
#include "mathlib.h"
#include "../src/universal/com_math.h"

#define	MAX_TOKEN_CHARS		1024	// max length of an individual token
#define MAX_INFO_STRING 1024
#define ERR_FATAL 0
#define ERR_DROP 1

typedef struct
{
	vec3_t origin;
	vec3_t axis[3];
} orientation_t;

void Com_Printf( const char *format, ... );

#ifdef __cplusplus
extern "C" {
#endif

void Com_Error( int code, const char *format, ... );

short BigShort( short l );
int BigLong( int l );
short LittleShort_Util( short l );
int LittleLong_Util( int l );
void Swap_InitLittleEndian( void );
void Swap_InitBigEndian( void );
void Swap_Init( void );

int I_strnicmp( const char *s0, const char *s1, int n );
int I_strncmp( const char *s0, const char *s1, int n );
int I_stricmp( const char *s0, const char *s1 );
int I_strcmp( const char *s0, const char *s1 );

int CanKeepStringPointer( const char *string );
void Com_Memcpy( void *dest, const void *src, const int count );
char *va( const char *format, ... );

void OrientationPosToWorldPos( const orientation_t *orient, const vec3_t pos, vec3_t out );
void OrientationDirToWorldDir( const orientation_t *orient, const vec3_t dir, vec3_t out );
void OrientationPlaneToWorldPlane( const orientation_t *orient, const vec4_t plane, vec4_t out );
void OrientationPosFromWorldPos( const orientation_t *orient, const vec3_t pos, vec3_t out );
void OrientationDirFromWorldDir( const orientation_t *orient, const vec3_t dir, vec3_t out );
void OrientationConcatenate( const orientation_t *orFirst, const orientation_t *orSecond, orientation_t *out );
void OrientationPlaneFromWorldPlane( const orientation_t *orient, const vec4_t plane, vec4_t out );
void ScaledOrientationPosToWorldPos( const orientation_t *orient, float scale, const vec3_t pos, vec3_t out );
void ScaledOrientationPlaneToWorldPlane( const orientation_t *orient, float scale, const vec4_t plane, vec4_t out );
void ScaledOrientationPosFromWorldPos( const orientation_t *orient, float scale, const vec3_t pos, vec3_t out );
void ScaledOrientationPlaneFromWorldPlane( const orientation_t *orient, float scale, const vec4_t plane, vec4_t out );

#ifdef __cplusplus
}
#endif

int Com_sprintf( char *dest, int size, const char *format, ... );
void Info_RemoveKey( char *s, const char *key );
void Info_RemoveKey_Big( char *s, const char *key );
void I_strncpyz( char *dest, const char *src, int destsize );
void I_strncat( char *dest, int size, const char *src );

__inline void Byte4SetNativeColor( unsigned char color[4], unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
	color[2] = r;
	color[1] = g;
	color[0] = b;
	color[3] = a;
}

#ifdef __cplusplus
extern const vec4_t colorBlack;
extern const vec4_t colorRed;
extern const vec4_t colorGreen;
extern const vec4_t colorLtGreen;
extern const vec4_t colorBlue;
extern const vec4_t colorLtBlue;
extern const vec4_t colorYellow;
extern const vec4_t colorLtYellow;
extern const vec4_t colorMdYellow;
extern const vec4_t colorMagenta;
extern const vec4_t colorCyan;
extern const vec4_t colorLtCyan;
extern const vec4_t colorMdCyan;
extern const vec4_t colorDkCyan;
extern const vec4_t colorWhite;
extern const vec4_t colorLtGrey;
extern const vec4_t colorMdGrey;
extern const vec4_t colorDkGrey;
extern const vec4_t colorOrange;
extern const vec4_t colorLtOrange;
inline bool Com_BitCheckAssert( const int array[], int bitNum, int size )
{
	assertMsg( bitNum < size * 8, va( "bitNum is %i, size is %i", bitNum, size ) );
	return (array[bitNum >> 5] & (1 << (bitNum & 31))) != 0;
}

inline void Com_BitSetAssert( int array[], int bitNum, int size )
{
	assertMsg( bitNum < size * 8, va( "bitNum is %i, size is %i", bitNum, size ) );
	array[bitNum >> 5] |= 1 << (bitNum & 31);
}

inline void Com_BitClearAssert( int array[], int bitNum, int size )
{
	assertMsg( bitNum < size * 8, va( "bitNum is %i, size is %i", bitNum, size ) );
	array[bitNum >> 5] &= ~(1 << (bitNum & 31));
}

inline int I_strlen( const char *s )
{
	return strlen( s );
}

// Inherited ColorBytes API pair (published Q3 q_shared.h; CoD2 July Xbox
// com_math.obj 006daaf0, 006dab48). Actual CoD2 declaration sites not recovered.
unsigned ColorBytes3( float r, float g, float b );
unsigned ColorBytes4( float r, float g, float b, float a );
#endif

#endif
