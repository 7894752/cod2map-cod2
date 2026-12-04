#include "../src/universal/assertive.h"
#include <stdio.h>
#include <string.h>
#include "targetplatform.h"

extern "C" void Error( const char *error, ... );

static const TargetPlatformInfo platformTable[PLATFORM_COUNT] =
{
	{ PLATFORM_XENON, "xenon", 0, "xenon", "materials" },
	{ PLATFORM_PC, "pc", 1, "pc", "materials" }
};

const TargetPlatformInfo *targetPlatform;


const TargetPlatformInfo *GetPlatformInfo( int platformId )
{
	assertWithInt( platformId >= 0 && platformId < PLATFORM_COUNT, platformId );
	assertWithInt( platformTable[platformId].platformId == platformId, platformId );
	return &platformTable[platformId];
}

#line 32
int SetTargetPlatform( const char *cmdlineSwitch )
{
	int platformIndex;

	assert( cmdlineSwitch );
	for ( platformIndex = 0; platformIndex < PLATFORM_COUNT; platformIndex++ )
	{
		if ( !stricmp( cmdlineSwitch, platformTable[platformIndex].cmdlineSwitch ) )
		{
			if ( targetPlatform && targetPlatform != &platformTable[platformIndex] )
			{
				Error( "Error: Target platform already set as %s, trying to set again as %s\n",
					targetPlatform->cmdlineSwitch, platformTable[platformIndex].cmdlineSwitch );
				return 0;
			}
			targetPlatform = &platformTable[platformIndex];
			return 1;
		}
	}
	return 0;
}

const TargetPlatformInfo *FindPlatformInfo( int platformId )
{
	int platformIndex;

	for ( platformIndex = 0; platformIndex < PLATFORM_COUNT; platformIndex++ )
	{
		if ( platformTable[platformIndex].platformId == platformId )
			return &platformTable[platformIndex];
	}
	return NULL;
}

void PrintPlatformList( void )
{
	int platformIndex;

	for ( platformIndex = 0; platformIndex < PLATFORM_COUNT; platformIndex++ )
		printf( "  %s\n", platformTable[platformIndex].cmdlineSwitch );
}

int CheckTargetPlatformSet( void )
{
	int platformIndex;

	if ( !targetPlatform )
	{
		printf( "No platform specified.  '-platform' must be set using one of the following:\n" );
		for ( platformIndex = 0; platformIndex < PLATFORM_COUNT; platformIndex++ )
			printf( "  %s\n", platformTable[platformIndex].cmdlineSwitch );
		return 0;
	}
	return 1;
}
