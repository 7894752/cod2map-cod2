#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../common/q_shared.h"
#include "assertive.h"
#include "com_math.h"
#include "com_memory.h"
#include "q_parse.h"
#include "dvar.h"
#include "../../common/q_round.h"
#include "../../common/byte4copy.h"

#define DVAR_POOL_SIZE				1280
#define DVAR_HASH_SIZE				256
#define DVAR_HASH_CHARACTER_BIAS	119
#define DVAR_INVALID_ENUM_INDEX		-1337
static bool isLoadingAutoExecGlobalFlag;
static bool isDvarSystemActive;
static float dvarVectorPool[12];
static int dvarVectorIndex;
static dvar_s *sortedDvars;
static const dvar_s *dvar_cheats;
static dvar_s *dvarHashTable[DVAR_HASH_SIZE];
static dvar_s dvarPool[DVAR_POOL_SIZE];
static int dvarCount;
int dvar_modifiedFlags;

static const char s_dvarNumberStrings[10][2] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
const char *s_dvarOff = "off";
const char *s_dvarOn = "on";

void Dvar_SetInAutoExec( bool inAutoExec )
{
	isLoadingAutoExecGlobalFlag = inAutoExec;
}

bool Dvar_IsSystemActive( void )
{
	return isDvarSystemActive;
}

static long generateHashValue( const char *fname )
{
	int i;
	long hash;

	if ( !fname )
		Com_Error( ERR_DROP, "null name in generateHashValue" );
	hash = 0;
	for ( i = 0; fname[i]; i++ )
		hash += tolower( fname[i] ) * (i + DVAR_HASH_CHARACTER_BIAS);
	return hash & (DVAR_HASH_SIZE - 1);
}

bool Dvar_IsValidName( const char *dvarName )
{
	int index;
	char nameChar;

	if ( !dvarName )
		return false;
	for ( index = 0; dvarName[index]; index++ )
	{
		nameChar = dvarName[index];
		if ( !isalnum( nameChar ) && nameChar != '_' )
			return false;
	}
	return true;
}

#line 103
static float *Dvar_TempVec( int components )
{
	float *vector;

	assertWithInt( components > 0, components );
	assertWithInt( components < ARRAY_COUNT( dvarVectorPool ), components );
	if ( dvarVectorIndex + components > ARRAY_COUNT( dvarVectorPool ) )
		dvarVectorIndex = 0;
	vector = &dvarVectorPool[dvarVectorIndex];
	dvarVectorIndex += components;
	return vector;
}

static void Dvar_AllocVectorMemory( dvar_s *dvar )
{
	dvar->current.vector = (float *)Z_MallocInternal( 3 * dvar->type * sizeof( float ) );
	dvar->latched.vector = dvar->current.vector + dvar->type;
	dvar->reset.vector = dvar->latched.vector + dvar->type;
}

static void Dvar_FreeVectorMemory( dvar_s *dvar )
{
	Z_FreeInternal( dvar->current.vector );
}

static const char *Dvar_AllocNameString( const char *name )
{
	return CopyStringInternal( name );
}

static void Dvar_FreeNameString( const char *name )
{
	Z_FreeInternal( (void *)name );
}

#line 148
static const char *Dvar_CopyString( const char *string )
{
	int len;

	assert( string );
	if ( !string[0] )
		return "";
	len = I_strlen( string );
	if ( !string[1] )
	{
		if ( string[0] >= '0' && string[0] <= '9' )
			return s_dvarNumberStrings[string[0] - '0'];
	}
	else if ( string[0] == 'o' )
	{
		if ( len == 3 )
		{
			if ( string[1] == 'f' && string[2] == 'f' && !string[3] )
				return s_dvarOff;
		}
		else if ( len == 2 && string[1] == 'n' && !string[2] )
			return s_dvarOn;
	}
	return CopyStringInternal( string );
}

static void Dvar_FreeString( const char *string )
{
	if ( string[0] && (string[1] || string[0] < '0' || string[0] > '9') && string != s_dvarOff && string != s_dvarOn )
		Z_FreeInternal( (void *)string );
}

static void Dvar_FreeCurrentString( dvar_s *dvar )
{
	if ( dvar->current.string != dvar->latched.string && dvar->current.string != dvar->reset.string )
		Dvar_FreeString( dvar->current.string );
	dvar->current.string = NULL;
}

static void Dvar_FreeLatchedString( dvar_s *dvar )
{
	if ( dvar->latched.string != dvar->current.string && dvar->latched.string != dvar->reset.string )
		Dvar_FreeString( dvar->latched.string );
	dvar->latched.string = NULL;
}

static void Dvar_FreeResetString( dvar_s *dvar )
{
	if ( dvar->reset.string != dvar->current.string && dvar->reset.string != dvar->latched.string )
		Dvar_FreeString( dvar->reset.string );
	dvar->reset.string = NULL;
}

static void Dvar_AssignCurrentString( dvar_s *dvar, const char *string )
{
	if ( dvar->latched.string && (string == dvar->latched.string || !strcmp( string, dvar->latched.string )) )
		dvar->current.string = dvar->latched.string;
	else if ( dvar->reset.string && (string == dvar->reset.string || !strcmp( string, dvar->reset.string )) )
		dvar->current.string = dvar->reset.string;
	else
		dvar->current.string = Dvar_CopyString( string );
}

static void Dvar_AssignLatchedString( dvar_s *dvar, const char *string )
{
	if ( dvar->current.string && (string == dvar->current.string || !strcmp( string, dvar->current.string )) )
		dvar->latched.string = dvar->current.string;
	else if ( dvar->reset.string && (string == dvar->reset.string || !strcmp( string, dvar->reset.string )) )
		dvar->latched.string = dvar->reset.string;
	else
		dvar->latched.string = Dvar_CopyString( string );
}

#line 234
static void Dvar_AssignResetString( dvar_s *dvar, const char *string )
{
	assert( string );
	if ( dvar->current.string && (string == dvar->current.string || !strcmp( string, dvar->current.string )) )
		dvar->reset.string = dvar->current.string;
	else if ( dvar->latched.string && (string == dvar->latched.string || !strcmp( string, dvar->latched.string )) )
		dvar->reset.string = dvar->latched.string;
	else
		dvar->reset.string = Dvar_CopyString( string );
}


const char *Dvar_EnumToString( const dvar_s *dvar )
{
	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_ENUM, dvar->name );
	assertMsg( dvar->domain.enumeration.strings, dvar->name );
	assertWithInt( dvar->current.integer >= 0 && dvar->current.integer < dvar->domain.enumeration.stringCount || dvar->current.integer == 0, dvar->current.integer );
	if ( !dvar->domain.enumeration.stringCount )
		return "";
	return dvar->domain.enumeration.strings[dvar->current.integer];
}

#line 260
const char *Dvar_IndexStringToEnumString( const dvar_s *dvar, const char *indexString )
{
	int indexStringLen;
	int charIndex;
	int enumIndex;

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_ENUM, dvar->name );
	assertMsg( dvar->domain.enumeration.strings, dvar->name );
	assertMsg( indexString, dvar->name );

#line 274
	if ( !dvar->domain.enumeration.stringCount )
		return "";
	indexStringLen = I_strlen( indexString );
	for ( charIndex = 0; charIndex < indexStringLen; charIndex++ )
	{
		if ( !isdigit( indexString[charIndex] ) )
			return "";
	}
	enumIndex = atoi( indexString );
	assertWithInt( enumIndex >= 0 && enumIndex < dvar->domain.enumeration.stringCount, enumIndex );
	return dvar->domain.enumeration.strings[enumIndex];
}

#line 296
static const char *Dvar_ValueToString( const dvar_s *dvar, DvarValue value )
{
	switch ( dvar->type )
	{
	case DVAR_TYPE_BOOL:
		return value.enabled ? "1" : "0";
	case DVAR_TYPE_INT:
		return va( "%i", value.integer );
	case DVAR_TYPE_FLOAT:
		return va( "%g", value.value );
	case DVAR_TYPE_FLOAT_2:
		return va( "%g %g", value.vector[0], value.vector[1] );
	case DVAR_TYPE_FLOAT_3:
		return va( "%g %g %g", value.vector[0], value.vector[1], value.vector[2] );
	case DVAR_TYPE_FLOAT_4:
		return va( "%g %g %g %g", value.vector[0], value.vector[1], value.vector[2], value.vector[3] );
	case DVAR_TYPE_COLOR:
		return va( "%g %g %g %g", value.color[0] * (1.0f / 255.0f), value.color[1] * (1.0f / 255.0f), value.color[2] * (1.0f / 255.0f), value.color[3] * (1.0f / 255.0f) );
	case DVAR_TYPE_ENUM:
		assertWithInt( value.integer >= 0 && value.integer < dvar->domain.enumeration.stringCount || value.integer == 0, value.integer );

		if ( !dvar->domain.enumeration.stringCount )
			return "";
		return dvar->domain.enumeration.strings[value.integer];
	case DVAR_TYPE_STRING:
		assertMsg( value.string, va( "%s", dvar->name ) );

#line 324
		return va( "%s", value.string );
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", dvar->type ) );
		return "";
	}
}


static bool Dvar_StringToBool( const char *string )
{
	assert( string );
	return atoi( string ) != 0;
}


static int Dvar_StringToInt( const char *string )
{
	assert( string );
	return atoi( string );
}


static float Dvar_StringToFloat( const char *string )
{
	assert( string );
	return (float)atof( string );
}


static float *Dvar_StringToVec2( const char *string )
{
	float *vector;

	assert( string );
	vector = Dvar_TempVec( 2 );
	Vec2Clear( vector );
	sscanf( string, "%g %g", &vector[0], &vector[1] );
	return vector;
}

#line 366
static float *Dvar_StringToVec3( const char *string )
{
	float *vector;

	assert( string );
	vector = Dvar_TempVec( 3 );
	Vec3Clear( vector );
	sscanf( string, "%g %g %g", &vector[0], &vector[1], &vector[2] );
	return vector;
}

#line 379
static float *Dvar_StringToVec4( const char *string )
{
	float *vector;

	assert( string );
	vector = Dvar_TempVec( 4 );
	Vec4Clear( vector );
	sscanf( string, "%g %g %g %g", &vector[0], &vector[1], &vector[2], &vector[3] );
	return vector;
}


#line 497
const char *Dvar_DisplayableValue( const dvar_s *dvar )
{
	assert( dvar );
	return Dvar_ValueToString( dvar, dvar->current );
}

#line 517
const char *Dvar_DisplayableResetValue( const dvar_s *dvar )
{
	assert( dvar );
	return Dvar_ValueToString( dvar, dvar->reset );
}

#line 537
const char *Dvar_DisplayableLatchedValue( const dvar_s *dvar )
{
	assert( dvar );
	return Dvar_ValueToString( dvar, dvar->latched );
}

static void Dvar_ClampVectorToDomain( float *vector, int components, float min, float max )
{
	int channel;

	for ( channel = 0; channel < components; channel++ )
	{
		if ( vector[channel] < min )
			vector[channel] = min;
		else if ( vector[channel] > max )
			vector[channel] = max;
	}
}

static bool Dvar_VectorInDomain( const float *vector, int components, float min, float max )
{
	int channel;

	for ( channel = 0; channel < components; channel++ )
	{
		if ( vector[channel] < min )
			return false;
		if ( vector[channel] > max )
			return false;
	}
	return true;
}

#line 585
static DvarValue Dvar_ClampValueToDomain( unsigned char type, DvarValue value, const DvarValue resetValue, DvarLimits domain )
{
	switch ( type )
	{
	case DVAR_TYPE_BOOL:
		value.enabled = value.enabled != 0;
		break;
	case DVAR_TYPE_INT:
		assert( domain.integer.min <= domain.integer.max );

#line 603
		if ( value.integer < domain.integer.min )
			value.integer = domain.integer.min;
		else if ( value.integer > domain.integer.max )
			value.integer = domain.integer.max;
		break;
	case DVAR_TYPE_FLOAT:
		if ( value.value < domain.value.min )
			value.value = domain.value.min;
		else if ( value.value > domain.value.max )
			value.value = domain.value.max;
		break;
	case DVAR_TYPE_FLOAT_2:
		Dvar_ClampVectorToDomain( value.vector, 2, domain.value.min, domain.value.max );
		break;
	case DVAR_TYPE_FLOAT_3:
		Dvar_ClampVectorToDomain( value.vector, 3, domain.value.min, domain.value.max );
		break;
	case DVAR_TYPE_FLOAT_4:
		Dvar_ClampVectorToDomain( value.vector, 4, domain.value.min, domain.value.max );
		break;
	case DVAR_TYPE_ENUM:
		if ( value.integer < 0 || value.integer >= domain.enumeration.stringCount )
		{
			value = resetValue;
			assertWithInt( value.integer >= 0 && value.integer < domain.enumeration.stringCount || value.integer == 0, value.integer );
#line 631
		}
		break;
	case DVAR_TYPE_STRING:
	case DVAR_TYPE_COLOR:
		break;
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", type ) );
		break;
	}
	return value;
}

#line 645
bool Dvar_ValueInDomain( unsigned char type, DvarValue value, DvarLimits domain )
{
	switch ( type )
	{
	case DVAR_TYPE_BOOL:
		assert( value.enabled == true || value.enabled == false );

		return true;
	case DVAR_TYPE_INT:
		assert( domain.integer.min <= domain.integer.max );

#line 669
		if ( value.integer < domain.integer.min )
			return false;
		return value.integer <= domain.integer.max ? true : false;
	case DVAR_TYPE_FLOAT:
		if ( value.value < domain.value.min )
			return false;
		if ( value.value > domain.value.max )
			return false;
		return true;
	case DVAR_TYPE_ENUM:
		return value.integer >= 0 && value.integer < domain.enumeration.stringCount || value.integer == 0;
	case DVAR_TYPE_FLOAT_2:
		return Dvar_VectorInDomain( value.vector, 2, domain.value.min, domain.value.max );
	case DVAR_TYPE_FLOAT_3:
		return Dvar_VectorInDomain( value.vector, 3, domain.value.min, domain.value.max );
	case DVAR_TYPE_FLOAT_4:
		return Dvar_VectorInDomain( value.vector, 4, domain.value.min, domain.value.max );
	case DVAR_TYPE_STRING:
	case DVAR_TYPE_COLOR:
		return true;
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", type ) );
		return false;
	}
}

#line 391
static int Dvar_StringToEnum( const DvarLimits *domain, const char *string )
{
	int stringIndex;
	int number;
	const char *digit;
	int len;

	assert( domain );
	assert( string );
	for ( stringIndex = 0; stringIndex < domain->enumeration.stringCount; stringIndex++ )
	{
		if ( !stricmp( string, domain->enumeration.strings[stringIndex] ) )
			return stringIndex;
	}
	number = 0;
	for ( digit = string; *digit; digit++ )
	{
		if ( *digit < '0' || *digit > '9' )
			return DVAR_INVALID_ENUM_INDEX;
		number = number * 10 + *digit - '0';
	}
	if ( number >= 0 && number < domain->enumeration.stringCount )
		return number;
	len = I_strlen( string );
	for ( stringIndex = 0; stringIndex < domain->enumeration.stringCount; stringIndex++ )
	{
		if ( !strnicmp( string, domain->enumeration.strings[stringIndex], len ) )
			return stringIndex;
	}
	return DVAR_INVALID_ENUM_INDEX;
}

static void Dvar_StringToColor( const char *string, unsigned char color[4] )
{
	float colorVec[4];

	Vec4Clear( colorVec );
	sscanf( string, "%g %g %g %g", &colorVec[0], &colorVec[1], &colorVec[2], &colorVec[3] );
	color[0] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, colorVec[0] ) ) );
	color[1] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, colorVec[1] ) ) );
	color[2] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, colorVec[2] ) ) );
	color[3] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, colorVec[3] ) ) );
}

#line 440
static DvarValue Dvar_StringToValue( unsigned char type, DvarLimits domain, const char *string )
{
	DvarValue value;

	assert( string );

#line 456
	switch ( type )
	{
	case DVAR_TYPE_BOOL:
		value.enabled = Dvar_StringToBool( string );
		break;
	case DVAR_TYPE_INT:
		value.integer = Dvar_StringToInt( string );
		break;
	case DVAR_TYPE_FLOAT:
		value.value = Dvar_StringToFloat( string );
		break;
	case DVAR_TYPE_FLOAT_2:
		value.vector = Dvar_StringToVec2( string );
		break;
	case DVAR_TYPE_FLOAT_3:
		value.vector = Dvar_StringToVec3( string );
		break;
	case DVAR_TYPE_FLOAT_4:
		value.vector = Dvar_StringToVec4( string );
		break;
	case DVAR_TYPE_ENUM:
		value.integer = Dvar_StringToEnum( &domain, string );
		break;
	case DVAR_TYPE_STRING:
		value.string = string;
		break;
	case DVAR_TYPE_COLOR:
		Dvar_StringToColor( string, value.color );
		break;
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", type ) );
		value.integer = 0;
		break;
	}
	return value;
}

#line 695
static void Dvar_VectorDomainToString( int components, DvarLimits domain, char *outBuffer, int outBufferLen )
{
	if ( domain.value.min != -FLT_MAX )
	{
		if ( domain.value.max != FLT_MAX )
			_snprintf( outBuffer, outBufferLen, "Domain is any %iD vector with components from %g to %g", components, domain.value.min, domain.value.max );
		else
			_snprintf( outBuffer, outBufferLen, "Domain is any %iD vector with components %g or bigger", components, domain.value.min );
	}
	else if ( domain.value.max != FLT_MAX )
		_snprintf( outBuffer, outBufferLen, "Domain is any %iD vector with components %g or smaller", components, domain.value.max );
	else
		_snprintf( outBuffer, outBufferLen, "Domain is any %iD vector", components );
}

#line 715
static const char *Dvar_DomainToString_Internal( unsigned char type, DvarLimits domain, char *outBuffer, int outBufferLen, int *outLineCount )
{
	char *outBufferEnd;
	int stringIndex;
	int charsWritten;

	assert( outBufferLen > 0 );

#line 742
	outBufferEnd = &outBuffer[outBufferLen];
	if ( outLineCount )
		*outLineCount = 0;
	switch ( type )
	{
	case DVAR_TYPE_BOOL:
		_snprintf( outBuffer, outBufferLen, "Domain is 0 or 1" );
		break;
	case DVAR_TYPE_INT:
		if ( domain.integer.min != INT_MIN )
		{
			if ( domain.integer.max != INT_MAX )
				_snprintf( outBuffer, outBufferLen, "Domain is any integer from %i to %i", domain.integer.min, domain.integer.max );
			else
				_snprintf( outBuffer, outBufferLen, "Domain is any integer %i or bigger", domain.integer.min );
		}
		else if ( domain.integer.max != INT_MAX )
			_snprintf( outBuffer, outBufferLen, "Domain is any integer %i or smaller", domain.integer.max );
		else
			_snprintf( outBuffer, outBufferLen, "Domain is any integer" );
		break;
	case DVAR_TYPE_FLOAT:
		if ( domain.value.min != -FLT_MAX )
		{
			if ( domain.value.max != FLT_MAX )
				_snprintf( outBuffer, outBufferLen, "Domain is any number from %g to %g", domain.value.min, domain.value.max );
			else
				_snprintf( outBuffer, outBufferLen, "Domain is any number %g or bigger", domain.value.min );
		}
		else if ( domain.value.max != FLT_MAX )
			_snprintf( outBuffer, outBufferLen, "Domain is any number %g or smaller", domain.value.max );
		else
			_snprintf( outBuffer, outBufferLen, "Domain is any number" );
		break;
	case DVAR_TYPE_FLOAT_2:
		Dvar_VectorDomainToString( 2, domain, outBuffer, outBufferLen );
		break;
	case DVAR_TYPE_FLOAT_3:
		Dvar_VectorDomainToString( 3, domain, outBuffer, outBufferLen );
		break;
	case DVAR_TYPE_FLOAT_4:
		Dvar_VectorDomainToString( 4, domain, outBuffer, outBufferLen );
		break;
	case DVAR_TYPE_STRING:
		_snprintf( outBuffer, outBufferLen, "Domain is any text" );
		break;
	case DVAR_TYPE_ENUM:
		charsWritten = _snprintf( outBuffer, outBufferEnd - outBuffer, "Domain is one of the following:" );
		if ( charsWritten < 0 )
			break;
		outBuffer += charsWritten;
		for ( stringIndex = 0; stringIndex < domain.enumeration.stringCount; stringIndex++ )
		{
			charsWritten = _snprintf( outBuffer, outBufferEnd - outBuffer, "\n  %2i: %s", stringIndex, domain.enumeration.strings[stringIndex] );
			if ( charsWritten < 0 )
				break;
			if ( outLineCount )
				++*outLineCount;
			outBuffer += charsWritten;
		}
		break;
	case DVAR_TYPE_COLOR:
		_snprintf( outBuffer, outBufferLen, "Domain is any 4-component color, in RGBA format" );
		break;
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", type ) );
		outBuffer[0] = 0;
		break;
	}
	outBufferEnd[-1] = 0;
	return outBuffer;
}

const char *Dvar_DomainToString( unsigned char type, DvarLimits domain, char *outBuffer, int outBufferLen )
{
	return Dvar_DomainToString_Internal( type, domain, outBuffer, outBufferLen, NULL );
}

#line 823
const char *Dvar_DomainToString_GetLines( unsigned char type, DvarLimits domain, char *outBuffer, int outBufferLen, int *outLineCount )
{
	assert( outLineCount );
	return Dvar_DomainToString_Internal( type, domain, outBuffer, outBufferLen, outLineCount );
}

void Dvar_PrintDomain( unsigned char type, DvarLimits domain )
{
	char domainBuffer[1024];

	Com_Printf( "  %s\n", Dvar_DomainToString( type, domain, domainBuffer, sizeof( domainBuffer ) ) );
}

#line 1037
static dvar_s *Dvar_FindMalleableVar( const char *dvarName )
{
	dvar_s *var;

	for ( var = dvarHashTable[generateHashValue( dvarName )]; var; var = var->hashNext )
	{
		if ( !I_stricmp( dvarName, var->name ) )
			return var;
	}
	return NULL;
}

const dvar_s *Dvar_FindVar( const char *dvarName )
{
	return Dvar_FindMalleableVar( dvarName );
}

#line 846
static bool Dvar_ValuesEqual( unsigned char type, DvarValue val0, DvarValue val1 )
{
	switch ( type )
	{
	case DVAR_TYPE_BOOL:
		return val0.enabled == val1.enabled;
	case DVAR_TYPE_INT:
	case DVAR_TYPE_ENUM:
		return val0.integer == val1.integer;
	case DVAR_TYPE_FLOAT:
		return val0.value == val1.value;
	case DVAR_TYPE_FLOAT_2:
		return Vec2Compare( val0.vector, val1.vector );
	case DVAR_TYPE_FLOAT_3:
		return Vec3Compare( val0.vector, val1.vector );
	case DVAR_TYPE_FLOAT_4:
		return Vec4Compare( val0.vector, val1.vector );
	case DVAR_TYPE_COLOR:
		return Byte4Compare( val0.color, val1.color );
	case DVAR_TYPE_STRING:
		assert( val0.string );
		assert( val1.string );

#line 870
		return strcmp( val0.string, val1.string ) == 0;
	default:
		sanityCheckFail( va( "unhandled dvar type '%i'", type ) );
		return false;
	}
}

static void Dvar_SetLatchedValue( dvar_s *dvar, DvarValue value )
{
	switch ( dvar->type )
	{
	case DVAR_TYPE_STRING:
		Dvar_FreeLatchedString( dvar );
		Dvar_AssignLatchedString( dvar, value.string );
		break;
	case DVAR_TYPE_FLOAT_2:
		Vec2Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_3:
		Vec3Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_4:
		Vec4Copy( value.vector, dvar->latched.vector );
		break;
	default:
		dvar->latched = value;
		break;
	}
}

#line 1077
void Dvar_ClearModified( const dvar_s *dvar )
{
	assert( dvar );
	((dvar_s *)dvar)->modified = false;
}


void Dvar_SetModified( const dvar_s *dvar )
{
	assert( dvar );
	((dvar_s *)dvar)->modified = true;
}

#line 1092
void Dvar_UpdateEnumDomain( const dvar_s *dvar, const char *stringTable[] )
{
	int stringCount;

	assert( dvar );
	assert( dvar->name );
	assertMsg( stringTable, dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_ENUM, va( "dvar %s type %i", dvar->name, dvar->type ) );

#line 1102
	for ( stringCount = 0; stringTable[stringCount]; stringCount++ )
		;
	assertMsg( dvar->reset.integer >= 0 && (dvar->reset.integer < stringCount || dvar->reset.integer == 0), va( "name %i reset %i count %i", dvar->name, dvar->reset.integer, stringCount ) );
	((dvar_s *)dvar)->domain.enumeration.stringCount = stringCount;
	((dvar_s *)dvar)->domain.enumeration.strings = stringTable;
	((dvar_s *)dvar)->current = Dvar_ClampValueToDomain( dvar->type, dvar->current, dvar->reset, dvar->domain );
	((dvar_s *)dvar)->latched = dvar->current;
}

#line 900
bool Dvar_HasLatchedValue( const dvar_s *dvar )
{
	return !Dvar_ValuesEqual( dvar->type, dvar->current, dvar->latched );
}

bool Dvar_IsAtDefaultValue( const dvar_s *dvar )
{
	return Dvar_ValuesEqual( dvar->type, dvar->current, dvar->reset );
}

#line 924
static void Dvar_SetVariant( dvar_s *dvar, DvarValue value, DvarSetSource source )
{
	assert( dvar );
	assert( dvar->name );

#line 947
	if ( !Dvar_ValueInDomain( dvar->type, value, dvar->domain ) )
	{
		Com_Printf( "'%s' is not a valid value for dvar '%s'\n", Dvar_ValueToString( dvar, value ), dvar->name );
		Dvar_PrintDomain( dvar->type, dvar->domain );
		if ( dvar->type == DVAR_TYPE_ENUM )
		{
			assertMsg( Dvar_ValueInDomain( dvar->type, dvar->reset, dvar->domain ), dvar->name );

#line 972
			Dvar_SetVariant( dvar, dvar->reset, source );
		}
		return;
	}
	if ( source == DVAR_SOURCE_EXTERNAL || source == DVAR_SOURCE_SCRIPT )
	{
		if ( dvar->flags & DVAR_ROM )
		{
			Com_Printf( "%s is read only.\n", dvar->name );
			return;
		}
		if ( dvar->flags & DVAR_INIT )
		{
			Com_Printf( "%s is write protected.\n", dvar->name );
			return;
		}
		if ( source == DVAR_SOURCE_EXTERNAL && (dvar->flags & DVAR_CHEAT) && !dvar_cheats->current.enabled )
		{
			Com_Printf( "%s is cheat protected.\n", dvar->name );
			return;
		}
		if ( dvar->flags & DVAR_LATCH )
		{
			Dvar_SetLatchedValue( dvar, value );
			if ( !Dvar_ValuesEqual( dvar->type, dvar->latched, dvar->current ) )
				Com_Printf( "%s will be changed upon restarting.\n", dvar->name );
			return;
		}
	}
	if ( Dvar_ValuesEqual( dvar->type, dvar->current, value ) )
	{
		Dvar_SetLatchedValue( dvar, dvar->current );
		return;
	}
	dvar_modifiedFlags |= dvar->flags;
	switch ( dvar->type )
	{
	case DVAR_TYPE_STRING:
		assert( dvar->name );
		assertMsg( value.string != dvar->current.string || value.string == dvar->latched.string || value.string == dvar->reset.string, dvar->name );
		Dvar_FreeCurrentString( dvar );
		Dvar_AssignCurrentString( dvar, value.string );
		Dvar_FreeLatchedString( dvar );
		dvar->latched.string = dvar->current.string;
		break;
	case DVAR_TYPE_FLOAT_2:
		Vec2Copy( value.vector, dvar->current.vector );
		Vec2Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_3:
		Vec3Copy( value.vector, dvar->current.vector );
		Vec3Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_4:
		Vec4Copy( value.vector, dvar->current.vector );
		Vec4Copy( value.vector, dvar->latched.vector );
		break;
	default:
		dvar->current = value;
		dvar->latched = value;
		break;
	}
	dvar->modified = true;
}

#line 1077
#line 1115
bool Dvar_GetBool( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return false;
	assertWithInt( dvar->type == DVAR_TYPE_BOOL || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_BOOL )
		return dvar->current.enabled;
	return Dvar_StringToBool( dvar->current.string );
}

#line 1131
int Dvar_GetInt( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return 0;
	assertWithInt( dvar->type == DVAR_TYPE_INT || dvar->type == DVAR_TYPE_ENUM || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_INT || dvar->type == DVAR_TYPE_ENUM )
		return dvar->current.integer;
	return Dvar_StringToInt( dvar->current.string );
}

#line 1147
float Dvar_GetFloat( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return 0.0f;
	assertWithInt( dvar->type == DVAR_TYPE_FLOAT || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_FLOAT )
		return dvar->current.value;
	return Dvar_StringToFloat( dvar->current.string );
}

#line 1163
const float *Dvar_GetFloat2( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return vec2_origin;
	assertWithInt( dvar->type == DVAR_TYPE_FLOAT_2 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_FLOAT_2 )
		return dvar->current.vector;
	return Dvar_StringToVec2( dvar->current.string );
}

#line 1179
const float *Dvar_GetFloat3( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return vec3_origin;
	assertWithInt( dvar->type == DVAR_TYPE_FLOAT_3 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_FLOAT_3 )
		return dvar->current.vector;
	return Dvar_StringToVec3( dvar->current.string );
}

#line 1195
const float *Dvar_GetFloat4( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return vec4_origin;
	assertWithInt( dvar->type == DVAR_TYPE_FLOAT_4 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_FLOAT_4 )
		return dvar->current.vector;
	return Dvar_StringToVec4( dvar->current.string );
}

#line 1211
const char *Dvar_GetString( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return "";
	assertWithInt( dvar->type == DVAR_TYPE_STRING || dvar->type == DVAR_TYPE_ENUM, dvar->type );
	if ( dvar->type == DVAR_TYPE_ENUM )
		return Dvar_EnumToString( dvar );
	return dvar->current.string;
}

const char *Dvar_GetVariantString( const char *dvarName )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return "";
	return Dvar_ValueToString( dvar, dvar->current );
}

#line 1248
void Dvar_GetUnpackedColor( const dvar_s *dvar, float expandedColor[4] )
{
	unsigned char color[4];

	assert( dvar );
	assertWithInt( dvar->type == DVAR_TYPE_COLOR || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->type );
	if ( dvar->type == DVAR_TYPE_COLOR )
		Byte4Copy( dvar->current.color, color );
	else
		Dvar_StringToColor( dvar->current.string, color );
	expandedColor[0] = color[0] * (1.0f / 255.0f);
	expandedColor[1] = color[1] * (1.0f / 255.0f);
	expandedColor[2] = color[2] * (1.0f / 255.0f);
	expandedColor[3] = color[3] * (1.0f / 255.0f);
}

void Dvar_GetUnpackedColorByName( const char *dvarName, float expandedColor[4] )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
	{
		Dvar_GetUnpackedColor( dvar, expandedColor );
		return;
	}
	Vec4Copy( colorWhite, expandedColor );
}

void Dvar_Shutdown( void )
{
	dvar_s *dvar;

	for ( dvar = sortedDvars; dvar; dvar = dvar->next )
	{
		if ( dvar->type == DVAR_TYPE_STRING )
		{
			Dvar_FreeCurrentString( dvar );
			Dvar_FreeResetString( dvar );
			Dvar_FreeLatchedString( dvar );
		}
		else if ( dvar->type == DVAR_TYPE_FLOAT_2 || dvar->type == DVAR_TYPE_FLOAT_3 || dvar->type == DVAR_TYPE_FLOAT_4 )
		{
			Dvar_FreeVectorMemory( dvar );
		}
		if ( dvar->flags & DVAR_SYS_EXTERNAL )
			Dvar_FreeNameString( dvar->name );
	}
	memset( dvarHashTable, 0, sizeof( dvarHashTable ) );
	dvarCount = 0;
	sortedDvars = NULL;
	dvar_cheats = NULL;
	dvar_modifiedFlags = 0;
	isDvarSystemActive = false;
}

#line 1309
static void Dvar_PerformUnregistration( dvar_s *dvar )
{
	float *vector;

	assert( dvar );
	if ( !(dvar->flags & DVAR_SYS_EXTERNAL) )
	{
		dvar->flags |= DVAR_SYS_EXTERNAL;
		dvar->name = Dvar_AllocNameString( dvar->name );
	}
	if ( dvar->type == DVAR_TYPE_STRING )
		return;
	if ( dvar->type == DVAR_TYPE_FLOAT_2 || dvar->type == DVAR_TYPE_FLOAT_3 || dvar->type == DVAR_TYPE_FLOAT_4 )
		vector = dvar->current.vector;
	else
		vector = NULL;
	dvar->current.string = Dvar_CopyString( Dvar_DisplayableLatchedValue( dvar ) );
	dvar->latched.string = dvar->current.string;
	Dvar_AssignResetString( dvar, Dvar_DisplayableResetValue( dvar ) );
	dvar->type = DVAR_TYPE_STRING;
	if ( vector )
		Z_FreeInternal( vector );
}

#line 1342
void Dvar_Unregister( const dvar_s *dvar, int sysFlag )
{
	assert( dvar );

#line 1348
	if ( dvar->flags & DVAR_SYS_EXTERNAL )
		return;
	assertWithInt( sysFlag == DVAR_SYS_GFX_DLL, sysFlag );
	assertMsg( dvar->flags & sysFlag, va( "%s: %i & %i", dvar->name, dvar->flags, sysFlag ) );
	assertWithInt( !(dvar->flags & DVAR_SYS_EXTERNAL), dvar->flags );
	((dvar_s *)dvar)->flags &= ~sysFlag;
	if ( !(dvar->flags & DVAR_SYS_MASK) )
		Dvar_PerformUnregistration( (dvar_s *)dvar );
}

#line 1363
void Dvar_UnregisterSystem( int sysFlag )
{
	dvar_s *dvar;

	assert( sysFlag == DVAR_SYS_GFX_DLL );
	for ( dvar = sortedDvars; dvar; dvar = dvar->next )
	{
		if ( dvar->flags & sysFlag )
			Dvar_Unregister( dvar, sysFlag );
	}
}


static void Dvar_UpdateResetValue( dvar_s *dvar, DvarValue value )
{
	assert( dvar );
	switch ( dvar->type )
	{
	case DVAR_TYPE_STRING:
		Dvar_FreeResetString( dvar );
		Dvar_AssignResetString( dvar, value.string );
		break;
	case DVAR_TYPE_FLOAT_2:
		Vec2Copy( value.vector, dvar->reset.vector );
		break;
	case DVAR_TYPE_FLOAT_3:
		Vec3Copy( value.vector, dvar->reset.vector );
		break;
	case DVAR_TYPE_FLOAT_4:
		Vec4Copy( value.vector, dvar->reset.vector );
		break;
	default:
		dvar->reset = value;
		break;
	}
}

#line 1405
void Dvar_ChangeResetValue( const dvar_s *dvar, DvarValue value )
{
	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->flags & DVAR_CHANGEABLE_RESET, dvar->name );
	Dvar_UpdateResetValue( (dvar_s *)dvar, value );
}

static void Dvar_UpdateValue( dvar_s *dvar, DvarValue value )
{
	switch ( dvar->type )
	{
	case DVAR_TYPE_STRING:
		if ( value.string != dvar->current.string )
		{
			Dvar_FreeCurrentString( dvar );
			Dvar_AssignCurrentString( dvar, value.string );
		}
		dvar->latched = value;
		break;
	case DVAR_TYPE_FLOAT_2:
		Vec2Copy( value.vector, dvar->current.vector );
		Vec2Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_3:
		Vec3Copy( value.vector, dvar->current.vector );
		Vec3Copy( value.vector, dvar->latched.vector );
		break;
	case DVAR_TYPE_FLOAT_4:
		Vec4Copy( value.vector, dvar->current.vector );
		Vec4Copy( value.vector, dvar->latched.vector );
		break;
	default:
		dvar->latched = value;
		dvar->current = value;
		break;
	}
}

#line 1451
static void Dvar_MakeExplicitType( dvar_s *dvar, const char *dvarName, unsigned char type, unsigned short flags, DvarValue resetValue, DvarLimits domain )
{
	DvarValue castValue;

	assertWithInt( dvar->type == DVAR_TYPE_STRING, dvar->type );
	dvar->type = type;
	dvar->domain = domain;
	if ( (flags & DVAR_ROM) || ((flags & DVAR_CHEAT) && dvar_cheats && !dvar_cheats->current.enabled) )
		castValue = resetValue;
	else
		castValue = Dvar_ClampValueToDomain( type, Dvar_StringToValue( type, domain, dvar->current.string ), resetValue, domain );
	if ( dvar->type != DVAR_TYPE_STRING )
		Dvar_FreeCurrentString( dvar );
	Dvar_FreeLatchedString( dvar );
	Dvar_FreeResetString( dvar );
	if ( dvar->type == DVAR_TYPE_FLOAT_2 || dvar->type == DVAR_TYPE_FLOAT_3 || dvar->type == DVAR_TYPE_FLOAT_4 )
		Dvar_AllocVectorMemory( dvar );
	Dvar_UpdateResetValue( dvar, resetValue );
	Dvar_UpdateValue( dvar, castValue );
	dvar_modifiedFlags |= flags;
}

static DvarValue Dvar_GetReinterpretedResetValue( dvar_s *dvar, DvarValue value, unsigned char type, unsigned short flags, DvarLimits domain )
{
	if ( (dvar->flags & DVAR_AUTOEXEC) && (flags & DVAR_SAVED) && !(dvar->flags & (DVAR_ROM | DVAR_INIT | DVAR_CHEAT)) )
		return Dvar_StringToValue( type, domain, dvar->reset.string );
	return value;
}

#line 1511
static void Dvar_ReinterpretDvar( dvar_s *dvar, const char *dvarName, unsigned char type, unsigned short flags, DvarValue value, DvarLimits domain )
{
	DvarValue resetValue;

	if ( (dvar->flags & DVAR_SYS_EXTERNAL) && !(flags & DVAR_SYS_EXTERNAL) )
	{
		assertWithInt( (dvar->flags & DVAR_SYS_MASK) == DVAR_SYS_EXTERNAL, dvar->flags );
		resetValue = Dvar_GetReinterpretedResetValue( dvar, value, type, flags, domain );
		Dvar_PerformUnregistration( dvar );
		Dvar_FreeNameString( dvar->name );
		dvar->flags &= ~DVAR_SYS_EXTERNAL;
		dvar->name = dvarName;
		Dvar_MakeExplicitType( dvar, dvarName, type, flags, resetValue, domain );
	}
}

static void Dvar_UpdateSystems( dvar_s *dvar, const char *dvarName, unsigned char type, unsigned short flags, DvarValue value, DvarLimits domain )
{
	if ( !(flags & DVAR_SYS_EXTERNAL) && (flags & DVAR_SYS_EXE) && !(dvar->flags & DVAR_SYS_EXE) )
	{
		dvar->name = dvarName;
		if ( dvar->type == DVAR_TYPE_ENUM )
			dvar->domain = domain;
	}
}

void Dvar_MakeLatchedValueCurrent( const dvar_s *dvar )
{
	Dvar_SetVariant( (dvar_s *)dvar, dvar->latched, DVAR_SOURCE_INTERNAL );
}

void Dvar_ClearLatchedValue( const dvar_s *dvar )
{
	if ( Dvar_HasLatchedValue( dvar ) )
		Dvar_SetLatchedValue( (dvar_s *)dvar, dvar->current );
}

#line 1569
static void Dvar_Reregister( dvar_s *dvar, const char *dvarName, unsigned char type, unsigned short flags, DvarValue resetValue, DvarLimits domain )
{
	assert( dvar );
	assert( dvarName );
	assertMsg( dvar->type == type || (dvar->flags & DVAR_SYS_EXTERNAL), va( "%s: %i != %i", dvarName, dvar->type, type ) );

#line 1580
	if ( (dvar->flags ^ flags) & DVAR_SYS_MASK )
	{
		Dvar_ReinterpretDvar( dvar, dvarName, type, flags, resetValue, domain );
		Dvar_UpdateSystems( dvar, dvarName, type, flags, resetValue, domain );
	}
	if ( (dvar->flags & DVAR_SYS_EXTERNAL) && dvar->type != type )
	{
		assertMsg( dvar->type == DVAR_TYPE_STRING, va( "dvar %s, type %i", dvar->name, dvar->type ) );

		Dvar_MakeExplicitType( dvar, dvarName, type, flags, resetValue, domain );
	}
	assertMsg( dvar->type == type, dvarName );
	assertMsg( (dvar->flags & (DVAR_CHANGEABLE_RESET|DVAR_SAVED|DVAR_AUTOEXEC)) || Dvar_ValuesEqual( type, dvar->reset, resetValue ), va( "dvar %s, %s != %s", dvarName, Dvar_DisplayableResetValue( dvar ), Dvar_ValueToString( dvar, resetValue ) ) );
	dvar->flags |= flags;
	if ( (dvar->flags & DVAR_CHEAT) && dvar_cheats && !dvar_cheats->current.enabled )
	{
		Dvar_SetVariant( dvar, dvar->reset, DVAR_SOURCE_INTERNAL );
		Dvar_SetLatchedValue( dvar, dvar->reset );
	}
	if ( dvar->flags & DVAR_LATCH )
		Dvar_MakeLatchedValueCurrent( dvar );
}

static const dvar_s *Dvar_RegisterNew( const char *dvarName, unsigned char type, unsigned short flags, DvarValue value, DvarLimits domain )
{
	dvar_s *dvar;
	dvar_s **sortedLink;
	long hash;

	if ( dvarCount >= DVAR_POOL_SIZE )
		Com_Error( ERR_FATAL, "Can't create dvar '%s': %i dvars already exist", dvarName, DVAR_POOL_SIZE );
	dvar = &dvarPool[dvarCount++];
	dvar->type = type;
	if ( flags & DVAR_SYS_EXTERNAL )
		dvar->name = Dvar_AllocNameString( dvarName );
	else
		dvar->name = dvarName;
	switch ( type )
	{
	case DVAR_TYPE_STRING:
		dvar->current.string = Dvar_CopyString( value.string );
		dvar->latched.string = dvar->current.string;
		dvar->reset.string = dvar->current.string;
		break;
	case DVAR_TYPE_FLOAT_2:
		Dvar_AllocVectorMemory( dvar );
		Vec2Copy( value.vector, dvar->current.vector );
		Vec2Copy( value.vector, dvar->latched.vector );
		Vec2Copy( value.vector, dvar->reset.vector );
		break;
	case DVAR_TYPE_FLOAT_3:
		Dvar_AllocVectorMemory( dvar );
		Vec3Copy( value.vector, dvar->current.vector );
		Vec3Copy( value.vector, dvar->latched.vector );
		Vec3Copy( value.vector, dvar->reset.vector );
		break;
	case DVAR_TYPE_FLOAT_4:
		Dvar_AllocVectorMemory( dvar );
		Vec4Copy( value.vector, dvar->current.vector );
		Vec4Copy( value.vector, dvar->latched.vector );
		Vec4Copy( value.vector, dvar->reset.vector );
		break;
	default:
		dvar->current = value;
		dvar->latched = value;
		dvar->reset = value;
		break;
	}
	dvar->domain = domain;
	dvar->modified = false;
	for ( sortedLink = &sortedDvars; *sortedLink; sortedLink = &(*sortedLink)->next )
	{
		if ( stricmp( dvar->name, (*sortedLink)->name ) < 0 )
			break;
	}
	dvar->next = *sortedLink;
	*sortedLink = dvar;
	dvar->flags = flags;
	hash = generateHashValue( dvarName );
	dvar->hashNext = dvarHashTable[hash];
	dvarHashTable[hash] = dvar;
	return dvar;
}

#line 1697
static const dvar_s *Dvar_RegisterVariant( const char *dvarName, unsigned char type, unsigned short flags, DvarValue value, DvarLimits domain )
{
	dvar_s *dvar;

	assertMsg( (flags & DVAR_SYS_MASK) != 0, dvarName );
	assertMsg( (flags & DVAR_SYS_EXTERNAL) || CanKeepStringPointer( dvarName ), dvarName );
	dvar = Dvar_FindMalleableVar( dvarName );
	if ( dvar )
	{
		Dvar_Reregister( dvar, dvarName, type, flags, value, domain );
		return dvar;
	}
	return Dvar_RegisterNew( dvarName, type, flags, value, domain );
}

const dvar_s *Dvar_RegisterBool( const char *dvarName, bool value, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	dvarValue.enabled = value;
	memset( &dvarDomain, 0, sizeof( dvarDomain ) );
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_BOOL, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterInt( const char *dvarName, int value, int min, int max, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	dvarValue.integer = value;
	dvarDomain.integer.min = min;
	dvarDomain.integer.max = max;
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_INT, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterFloat( const char *dvarName, float value, float min, float max, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	dvarValue.value = value;
	dvarDomain.value.min = min;
	dvarDomain.value.max = max;
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_FLOAT, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterVec2( const char *dvarName, float x, float y, float min, float max, unsigned short flags )
{
	float vector[2];
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	Vec2Set( vector, x, y );
#line 1752
	dvarValue.vector = vector;
	dvarDomain.value.min = min;
	dvarDomain.value.max = max;
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_FLOAT_2, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterVec3( const char *dvarName, float x, float y, float z, float min, float max, unsigned short flags )
{
	float vector[3];
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	Vec3Set( vector, x, y, z );
#line 1767
	dvarValue.vector = vector;
	dvarDomain.value.min = min;
	dvarDomain.value.max = max;
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_FLOAT_3, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterVec4( const char *dvarName, float x, float y, float z, float w, float min, float max, unsigned short flags )
{
	float vector[4];
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	Vec4Set( vector, x, y, z, w );
#line 1783
	dvarValue.vector = vector;
	dvarDomain.value.min = min;
	dvarDomain.value.max = max;
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_FLOAT_4, flags, dvarValue, dvarDomain );
}

#line 1792
const dvar_s *Dvar_RegisterString( const char *dvarName, const char *value, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	assert( dvarName );
	assert( value );
	assertMsg( (flags & DVAR_SYS_EXTERNAL) || CanKeepStringPointer( value ), dvarName );
	dvarValue.string = value;
	memset( &dvarDomain, 0, sizeof( dvarDomain ) );
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_STRING, flags, dvarValue, dvarDomain );
}

#line 1807
const dvar_s *Dvar_RegisterEnum( const char *dvarName, const char *valueList[], int defaultIndex, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	assert( dvarName );
	assert( valueList );

	dvarValue.integer = defaultIndex;
	dvarDomain.enumeration.strings = valueList;
	for ( dvarDomain.enumeration.stringCount = 0; valueList[dvarDomain.enumeration.stringCount]; dvarDomain.enumeration.stringCount++ )
		;
	assertMsg( defaultIndex >= 0 && defaultIndex < dvarDomain.enumeration.stringCount || defaultIndex == 0, dvarName );
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_ENUM, flags, dvarValue, dvarDomain );
}

const dvar_s *Dvar_RegisterColor( const char *dvarName, float r, float g, float b, float a, unsigned short flags )
{
	DvarValue dvarValue;
	DvarLimits dvarDomain;

	dvarValue.color[0] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, r ) ) );
	dvarValue.color[1] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, g ) ) );
	dvarValue.color[2] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, b ) ) );
	dvarValue.color[3] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, a ) ) );
	memset( &dvarDomain, 0, sizeof( dvarDomain ) );
	return Dvar_RegisterVariant( dvarName, DVAR_TYPE_COLOR, flags, dvarValue, dvarDomain );
}

#line 1839
void Dvar_SetBoolFromSource( const dvar_s *dvar, bool value, DvarSetSource source )
{
	DvarValue newValue;

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_BOOL || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_BOOL )
		newValue.enabled = value;
	else
		newValue.string = value ? "1" : "0";
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 1864
void Dvar_SetIntFromSource( const dvar_s *dvar, int value, DvarSetSource source )
{
	DvarValue newValue;
	char string[32];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_INT || dvar->type == DVAR_TYPE_ENUM || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_INT || dvar->type == DVAR_TYPE_ENUM )
	{
		newValue.integer = value;
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%i", value );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 1895
void Dvar_SetFloatFromSource( const dvar_s *dvar, float value, DvarSetSource source )
{
	DvarValue newValue;
	char string[32];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_FLOAT || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_FLOAT )
	{
		newValue.value = value;
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%g", value );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 1926
void Dvar_SetVec2FromSource( const dvar_s *dvar, float x, float y, DvarSetSource source )
{
	DvarValue newValue;
	float vector[2];
	char string[64];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_FLOAT_4 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_FLOAT_4 )
	{
		Vec2Set( vector, x, y );
#line 1939
		newValue.vector = vector;
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%g %g", x, y );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 1959
void Dvar_SetVec3FromSource( const dvar_s *dvar, float x, float y, float z, DvarSetSource source )
{
	DvarValue newValue;
	float vector[3];
	char string[96];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_FLOAT_3 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_FLOAT_3 )
	{
		Vec3Set( vector, x, y, z );
#line 1973
		newValue.vector = vector;
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%g %g %g", x, y, z );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 1992
void Dvar_SetVec4FromSource( const dvar_s *dvar, float x, float y, float z, float w, DvarSetSource source )
{
	DvarValue newValue;
	float vector[4];
	char string[128];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_FLOAT_4 || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_FLOAT_4 )
	{
		Vec4Set( vector, x, y, z, w );
#line 2007
		newValue.vector = vector;
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%g %g %g %g", x, y, z, w );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 2025
static void Dvar_SetStringFromSource( const dvar_s *dvar, const char *string, DvarSetSource source )
{
	DvarValue newValue;
	char stringCopy[1024];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_STRING || dvar->type == DVAR_TYPE_ENUM, dvar->name );
	assert( string );

	if ( dvar->type == DVAR_TYPE_STRING )
	{
		I_strncpyz( stringCopy, string, sizeof( stringCopy ) );
		newValue.string = stringCopy;
	}
	else
	{
		newValue.integer = Dvar_StringToEnum( &dvar->domain, string );
		assertMsg( newValue.integer != DVAR_INVALID_ENUM_INDEX, va( "%s doesn't include %s", dvar->name, string ) );
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

#line 2058
void Dvar_SetColorFromSource( const dvar_s *dvar, float r, float g, float b, float a, DvarSetSource source )
{
	DvarValue newValue;
	char string[128];

	assert( dvar );
	assert( dvar->name );
	assertMsg( dvar->type == DVAR_TYPE_COLOR || (dvar->type == DVAR_TYPE_STRING && (dvar->flags & DVAR_SYS_EXTERNAL)), dvar->name );
	if ( dvar->type == DVAR_TYPE_COLOR )
	{
		newValue.color[0] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, r ) ) );
		newValue.color[1] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, g ) ) );
		newValue.color[2] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, b ) ) );
		newValue.color[3] = (unsigned char)FastRound( 255.0f * I_fmax( 0.0f, I_fmin( 1.0f, a ) ) );
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%g %g %g %g", r, g, b, a );
		newValue.string = string;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

void Dvar_SetBool( const dvar_s *dvar, bool value )
{
	Dvar_SetBoolFromSource( dvar, value, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetInt( const dvar_s *dvar, int value )
{
	Dvar_SetIntFromSource( dvar, value, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetFloat( const dvar_s *dvar, float value )
{
	Dvar_SetFloatFromSource( dvar, value, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetVec2( const dvar_s *dvar, float x, float y )
{
	Dvar_SetVec2FromSource( dvar, x, y, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetVec3( const dvar_s *dvar, float x, float y, float z )
{
	Dvar_SetVec3FromSource( dvar, x, y, z, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetVec4( const dvar_s *dvar, float x, float y, float z, float w )
{
	Dvar_SetVec4FromSource( dvar, x, y, z, w, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetString( const dvar_s *dvar, const char *value )
{
	Dvar_SetStringFromSource( dvar, value, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetColor( const dvar_s *dvar, float r, float g, float b, float a )
{
	Dvar_SetColorFromSource( dvar, r, g, b, a, DVAR_SOURCE_INTERNAL );
}

static void Dvar_SetFromStringFromSource( const dvar_s *dvar, const char *string, DvarSetSource source )
{
	char buf[1024];
	DvarValue newValue;

	I_strncpyz( buf, string, sizeof( buf ) );
	newValue = Dvar_StringToValue( dvar->type, dvar->domain, buf );
	if ( dvar->type == DVAR_TYPE_ENUM && newValue.integer == DVAR_INVALID_ENUM_INDEX )
	{
		Com_Printf( "'%s' is not a valid value for dvar '%s'\n", buf, dvar->name );
		Dvar_PrintDomain( dvar->type, dvar->domain );
		newValue = dvar->reset;
	}
	Dvar_SetVariant( (dvar_s *)dvar, newValue, source );
}

void Dvar_SetFromString( const dvar_s *dvar, const char *string )
{
	Dvar_SetFromStringFromSource( dvar, string, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetBoolByName( const char *dvarName, bool value )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetBool( dvar, value );
	else
		Dvar_RegisterString( dvarName, value ? "1" : "0", DVAR_SYS_EXTERNAL );
}

void Dvar_SetIntByName( const char *dvarName, int value )
{
	const dvar_s *dvar;
	char string[32];

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
	{
		Dvar_SetInt( dvar, value );
	}
	else
	{
		Com_sprintf( string, sizeof( string ), "%i", value );
		Dvar_RegisterString( dvarName, string, DVAR_SYS_EXTERNAL );
	}
}

void Dvar_SetFloatByName( const char *dvarName, float value )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetFloat( dvar, value );
	else
		Dvar_RegisterString( dvarName, va( "%g", value ), DVAR_SYS_EXTERNAL );
}

void Dvar_SetVec2ByName( const char *dvarName, float x, float y )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetVec2( dvar, x, y );
	else
		Dvar_RegisterString( dvarName, va( "%g %g", x, y ), DVAR_SYS_EXTERNAL );
}

void Dvar_SetVec3ByName( const char *dvarName, float x, float y, float z )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetVec3( dvar, x, y, z );
	else
		Dvar_RegisterString( dvarName, va( "%g %g %g", x, y, z ), DVAR_SYS_EXTERNAL );
}

void Dvar_SetVec4ByName( const char *dvarName, float x, float y, float z, float w )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetVec4( dvar, x, y, z, w );
	else
		Dvar_RegisterString( dvarName, va( "%g %g %g %g", x, y, z, w ), DVAR_SYS_EXTERNAL );
}

void Dvar_SetStringByName( const char *dvarName, const char *value )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetString( dvar, value );
	else
		Dvar_RegisterString( dvarName, value, DVAR_SYS_EXTERNAL );
}

void Dvar_SetColorByName( const char *dvarName, unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( dvar )
		Dvar_SetColor( dvar, r, g, b, a );
	else
		Dvar_RegisterString( dvarName, va( "%g %g %g %g", r, g, b, a ), DVAR_SYS_EXTERNAL );
}

const dvar_s *Dvar_SetFromStringByNameFromSource( const char *dvarName, const char *string, DvarSetSource source )
{
	const dvar_s *dvar;

	dvar = Dvar_FindVar( dvarName );
	if ( !dvar )
		return Dvar_RegisterString( dvarName, string, DVAR_SYS_EXTERNAL );
	Dvar_SetFromStringFromSource( dvar, string, source );
	return dvar;
}

void Dvar_SetFromStringByName( const char *dvarName, const char *string )
{
	Dvar_SetFromStringByNameFromSource( dvarName, string, DVAR_SOURCE_INTERNAL );
}

void Dvar_SetCommand( const char *dvarName, const char *string )
{
	const dvar_s *dvar;

	dvar = Dvar_SetFromStringByNameFromSource( dvarName, string, DVAR_SOURCE_EXTERNAL );
	if ( dvar && isLoadingAutoExecGlobalFlag )
	{
		Dvar_AddFlags( dvar, DVAR_AUTOEXEC );
		Dvar_UpdateResetValue( (dvar_s *)dvar, dvar->current );
	}
}

#line 2318
void Dvar_AddFlags( const dvar_s *dvar, int flags )
{
	assert( dvar );
	assertWithInt( (flags & (DVAR_CHEAT | DVAR_INIT | DVAR_ROM | DVAR_SYS_MASK | DVAR_LATCH)) == 0, flags );
	((dvar_s *)dvar)->flags |= flags;
}


void Dvar_Reset( const dvar_s *dvar, DvarSetSource setSource )
{
	assert( dvar );
	Dvar_SetVariant( (dvar_s *)dvar, dvar->reset, setSource );
}

void Dvar_SetCheatState( void )
{
	dvar_s *dvar;

	for ( dvar = sortedDvars; dvar; dvar = dvar->next )
	{
		if ( dvar->flags & DVAR_CHEAT )
			Dvar_Reset( dvar, DVAR_SOURCE_INTERNAL );
	}
}

void Dvar_Init( void )
{
	isDvarSystemActive = true;
	dvar_cheats = Dvar_RegisterBool( "sv_cheats", false, DVAR_SYS_EXE | DVAR_INIT | DVAR_SYSTEMINFO );
}

bool Dvar_AnyLatchedValues( void )
{
	dvar_s *dvar;

	for ( dvar = sortedDvars; dvar; dvar = dvar->next )
	{
		if ( Dvar_HasLatchedValue( dvar ) )
			return true;
	}
	return false;
}

#line 2430
int Dvar_SerializeDvars( char *buf, unsigned int flags )
{
	int pos;
	int hash;
	const dvar_s *var;
	const char *stringValue;

	pos = 0;
	for ( hash = 0; hash < ARRAY_COUNT( dvarHashTable ); hash++ )
	{
		for ( var = dvarHashTable[hash]; var; var = var->hashNext )
		{
			if ( !(var->flags & flags) )
				continue;
			assert( var->name );

			if ( buf )
				strcpy( &buf[pos], var->name );
			pos += strlen( var->name ) + 1;
			stringValue = Dvar_DisplayableValue( var );
			assertMsg( stringValue, va( "dvar name: '%s'", var->name ) );
			if ( buf )
				strcpy( &buf[pos], stringValue );
			pos += strlen( stringValue ) + 1;
		}
	}
	return pos;
}

#line 2470
void Dvar_DeserializeDvars( const char *buf, int len )
{
	int pos;
	const char *name;
	const char *value;
	dvar_s *dvar;

	assert( buf );

#line 2494
	pos = 0;
	while ( pos < len )
	{
		name = &buf[pos];
		pos += strlen( name ) + 1;
		value = &buf[pos];
		pos += strlen( value ) + 1;
		dvar = Dvar_FindMalleableVar( name );
		if ( dvar )
			Dvar_SetVariant( dvar, Dvar_StringToValue( dvar->type, dvar->domain, value ), DVAR_SOURCE_INTERNAL );
		else
			Dvar_RegisterString( name, value, DVAR_SYS_EXTERNAL );
	}
	assert( pos == len );
}

void Dvar_ResetDvars( unsigned int filter, DvarSetSource setSource )
{
	dvar_s *dvar;

	for ( dvar = sortedDvars; dvar; dvar = dvar->next )
	{
		if ( dvar->flags & filter )
			Dvar_Reset( dvar, setSource );
	}
}

#line 2545
int Com_SaveDvarsToBuffer( const char *dvarnames[], int numDvars, char *buffer, int bufsize )
{
	int i;
	const dvar_s *dvar;
	int written;

	Com_Error( ERR_FATAL, "Com_SaveDvarsToBuffer not handled" );
	for ( i = 0; i < numDvars; i++ )
	{
		dvar = Dvar_FindVar( dvarnames[i] );
		assert( dvar );
		written = _snprintf( buffer, bufsize, "%s \"%s\"\n", dvar->name, Dvar_DisplayableValue( dvar ) );
		if ( written < 0 )
			return 0;
		buffer += written;
		bufsize -= written;
	}
	return 1;
}

#line 2576
int Com_LoadDvarsFromBuffer( const char *dvarnames[], int numDvars, const char *buffer, const char *filename )
{
	int i;
	const dvar_s *dvar;
	const char *token;
	bool wasRead[16384];
	int numRead;

	Com_Error( ERR_FATAL, "Com_LoadDvarsFromBuffer not handled" );
	assert( numDvars < ARRAY_COUNT( wasRead ) );
	memset( wasRead, 0, numDvars );
	numRead = 0;

	for ( i = 0; i < numDvars; i++ )
	{
		dvar = Dvar_FindVar( dvarnames[i] );
		assert( dvar );
		Dvar_Reset( dvar, DVAR_SOURCE_INTERNAL );
	}
	Com_BeginParseSession( filename );
	for ( token = Com_Parse( &buffer ); *token; token = Com_Parse( &buffer ) )
	{
		for ( i = 0; i < numDvars; i++ )
		{
			if ( !stricmp( token, dvarnames[i] ) )
				goto found;
		}
		Com_Printf( "^3WARNING: unknown dvar '%s' in file '%s'\n", token, filename );
		goto next;
found:
		{
			dvar = Dvar_FindVar( dvarnames[i] );
			assert( dvar );
			Dvar_SetFromString( dvar, Com_ParseOnLine( &buffer ) );
			if ( !wasRead[i] )
			{
				wasRead[i] = true;
				numRead++;
			}
		}
next:
		Com_SkipRestOfLine( &buffer );
	}
	Com_EndParseSession();
	if ( numRead == numDvars )
		return 1;
	Com_Printf( "^1ERROR: the following dvars were not specified in file '%s'\n", filename );
	for ( i = 0; i < numDvars; i++ )
	{
		if ( !wasRead[i] )
			Com_Printf( "^1  %s\n", dvarnames[i] );
	}
	return 0;
}

int marker_dvar;
