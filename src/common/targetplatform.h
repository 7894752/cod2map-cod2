/*
===========================================================================
cod2map (Call of Duty 2 tools, 2006) - target platform table (common/targetplatform).

No symbol evidence exists for this tool-only file: type, field and function
names are descriptive reconstructions (strings: 'xenon', 'pc', '-platform').
The global 'targetPlatform' is named by the assert text in writebsp.c/bsp.c.
The C files (bsp.c, vis.c, writebsp.c) call these functions -> C linkage.
===========================================================================
*/

#ifndef __TARGETPLATFORM_H__
#define __TARGETPLATFORM_H__

enum
{
	PLATFORM_XENON,
	PLATFORM_PC,
	PLATFORM_COUNT
};

typedef struct TargetPlatformInfo
{
	int platformId;
	const char *cmdlineSwitch;
	int littleEndian;
	const char *dirName;
	const char *materialDirectory;
} TargetPlatformInfo;

#ifdef __cplusplus
extern "C" {
#endif

extern const TargetPlatformInfo *targetPlatform;

const TargetPlatformInfo *GetPlatformInfo( int platformId );
int SetTargetPlatform( const char *cmdlineSwitch );
const TargetPlatformInfo *FindPlatformInfo( int platformId );
void PrintPlatformList( void );
int CheckTargetPlatformSet( void );

#ifdef __cplusplus
}
#endif

#endif
