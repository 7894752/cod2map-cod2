#include <windows.h>
#include "../../common/q_shared.h"
#include <io.h>
#include <direct.h>
int marker_win_shared;
#define MAX_OSPATH 256
typedef int fileHandle_t;

int FS_Read( void *buffer, int len, fileHandle_t f );
int FS_Seek( fileHandle_t f, long offset, int origin );
bool Com_FilterPath( const char *filter, const char *name, int casesensitive );
extern "C" char *CopyStringInternal( const char *in );
extern "C" void *Z_MallocInternal( int size );
extern "C" void Z_FreeInternal( void *ptr );
int I_stricmpwild( const char *wild, const char *s );
#define MAX_FOUND_FILES     0x1000


/*
==============
Sys_Mkdir
==============
*/
void Sys_Mkdir( const char *path ) {
	_mkdir( path );
}

/*
==============
Sys_Cwd
==============
*/
char *Sys_Cwd( void ) {
	static char cwd[MAX_OSPATH];

	_getcwd( cwd, sizeof( cwd ) - 1 );
	cwd[MAX_OSPATH - 1] = 0;

	return cwd;
}

/*
==============
Sys_DefaultCDPath
==============
*/
char *Sys_DefaultCDPath( void ) {
	return "";
}

/*
=============
Sys_DefaultHomePath
=============
*/
char *Sys_DefaultHomePath( void ) {
	return NULL;
}

/*
=============
Sys_DefaultInstallPath
=============
*/
const char *Sys_DefaultInstallPath( void )
{
	static char exePath[MAX_OSPATH];
	HMODULE module;
	int len;

	if ( !exePath[0] )
	{
		module = GetModuleHandleA( NULL );
		len = GetModuleFileNameA( module, exePath, sizeof( exePath ) );
		if ( len == sizeof( exePath ) )
			len = sizeof( exePath ) - 1;
		while ( len )
		{
			if ( exePath[len] == '\\' || exePath[len] == '/' || exePath[len] == ':' )
				break;
			len--;
		}
		exePath[len] = 0;
	}
	return exePath;
}

/*
=============
Sys_ListFilteredFiles
=============
*/
void Sys_ListFilteredFiles( const char *basedir, char *subdirs,
                                     char *filter, char **list, int *numfiles ) {

	char search[MAX_OSPATH], filename[MAX_OSPATH];
	struct _finddata_t findinfo;
	long findhandle;

	if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
		return;
	}

	if ( strlen( subdirs ) ) {
		Com_sprintf( search, sizeof( search ), "%s\\%s\\*", basedir, subdirs );
	} else {
		Com_sprintf( search, sizeof( search ), "%s\\*", basedir );
	}

	findhandle = _findfirst( search, &findinfo );
	if ( findhandle == -1 ) {
		return;
	}

	do {
		if ( ( findinfo.attrib & _A_SUBDIR )
		     && ( !I_stricmp( findinfo.name, "." )
		       || !I_stricmp( findinfo.name, ".." )
		       || !I_stricmp( findinfo.name, "CVS" ) ) ) {
			continue;
		}

		if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
			break;
		}

		if ( subdirs ) {
			Com_sprintf( filename, sizeof( filename ), "%s\\%s", subdirs, findinfo.name );
		} else {
			Com_sprintf( filename, sizeof( filename ), "%s", findinfo.name );
		}

		if ( !Com_FilterPath( filter, filename, qfalse ) ) {
			continue;
		}
		list[*numfiles] = CopyStringInternal( filename );
		( *numfiles )++;
	} while ( _findnext( findhandle, &findinfo ) != -1 );

	_findclose( findhandle );
}

static bool HasFileExtension( const char *name, const char *extension )
{
	char search[256];

	Com_sprintf( search, sizeof( search ), "*.%s", extension );
	return I_stricmpwild( search, name ) == 0;
}

/* Enumerate files or subdirectories, with an optional filename filter. */
/*
=============
Sys_ListFiles
=============
*/
char **Sys_ListFiles( const char *directory, const char *extension,
                      char *filter, int *numfiles, int wantsubs ) {
	char search[MAX_OSPATH];
	int nfiles;
	char **listCopy;
	char *list[MAX_FOUND_FILES];
	struct _finddata_t findinfo;
	long findhandle;
	int flag;
	int i;

	if ( filter ) {
		nfiles = 0;
		Sys_ListFilteredFiles( directory, "", filter, list, &nfiles );

		list[nfiles] = NULL;
		*numfiles = nfiles;

		if ( !nfiles ) {
			return NULL;
		}

		listCopy = (char **)Z_MallocInternal( ( nfiles + 1 ) * sizeof( *listCopy ) );
		for ( i = 0 ; i < nfiles ; i++ ) {
			listCopy[i] = list[i];
		}
		listCopy[i] = NULL;

		return listCopy;
	}

	if ( !extension ) {
		extension = "";
	}

	if ( extension[0] == '/' && extension[1] == 0 ) {
		extension = "";
		flag = 0;
	} else {
		flag = _A_SUBDIR;
	}

	if ( extension[0] ) {
		Com_sprintf( search, sizeof( search ), "%s\\*.%s", directory, extension );
	} else {
		Com_sprintf( search, sizeof( search ), "%s\\*", directory );
	}

	nfiles = 0;

	findhandle = _findfirst( search, &findinfo );
	if ( findhandle == -1 ) {
		*numfiles = 0;
		return NULL;
	}

	do {
		if ( ( !wantsubs && flag ^ ( findinfo.attrib & _A_SUBDIR ) ) || ( wantsubs && findinfo.attrib & _A_SUBDIR ) ) {
			if ( ( findinfo.attrib & _A_SUBDIR )
				&& ( !I_stricmp( findinfo.name, "." )
					|| !I_stricmp( findinfo.name, ".." )
					|| !I_stricmp( findinfo.name, "CVS" ) ) ) {
				continue;
			}
			if ( extension[0] && !HasFileExtension( findinfo.name, extension ) ) {
				continue;
			}
			list[nfiles] = CopyStringInternal( findinfo.name );
			nfiles++;
			if ( nfiles == MAX_FOUND_FILES - 1 ) {
				break;
			}
		}
	} while ( _findnext( findhandle, &findinfo ) != -1 );

	list[nfiles] = NULL;
	_findclose( findhandle );
	*numfiles = nfiles;

	if ( !nfiles ) {
		return NULL;
	}

	listCopy = (char **)Z_MallocInternal( ( nfiles + 1 ) * sizeof( *listCopy ) );
	for ( i = 0 ; i < nfiles ; i++ ) {
		listCopy[i] = list[i];
	}
	listCopy[i] = NULL;

	return listCopy;
}

/* Release every owned filename and the pointer list. */
/*
=============
Sys_FreeFileList
=============
*/
void Sys_FreeFileList( char **list ) {
	int i;

	if ( !list ) {
		return;
	}

	for ( i = 0 ; list[i] ; i++ ) {
		Z_FreeInternal( list[i] );
	}

	Z_FreeInternal( list );
}

/* Ignore the special directory entries when testing for usable contents. */
/*
=============
Sys_DirectoryHasContents
=============
*/
int Sys_DirectoryHasContents( const char *path ) {
	struct _finddata_t findinfo;
	long findhandle;
	char search[MAX_OSPATH];

	Com_sprintf( search, sizeof( search ), "%s\\*", path );
	findhandle = _findfirst( search, &findinfo );
	if ( findhandle == -1 ) {
		return 0;
	}

	do {
		if ( !( findinfo.attrib & _A_SUBDIR )
			|| ( I_stricmp( findinfo.name, "." )
				&& I_stricmp( findinfo.name, ".." )
				&& I_stricmp( findinfo.name, "CVS" ) ) ) {
			return 1;
		}
	} while ( _findnext( findhandle, &findinfo ) != -1 );
	return 0;
}

/*
===============
Sys_InitStreamThread

================
*/
void Sys_InitStreamThread( void ) {
}

/*
===============
Sys_ShutdownStreamThread

================
*/
void Sys_ShutdownStreamThread( void ) {
}

/*
===============
Sys_BeginStreamedFile

================
*/
void Sys_BeginStreamedFile( int f, int readAhead ) {
}

/*
===============
Sys_EndStreamedFile

================
*/
void Sys_EndStreamedFile( int f ) {
}

/*
===============
Sys_StreamedRead

================
*/
int Sys_StreamedRead( void *buffer, int size, int count, fileHandle_t f ) {
	return FS_Read( buffer, size * count, f );
}

/*
===============
Sys_StreamSeek

================
*/
void Sys_StreamSeek( fileHandle_t f, int offset, int origin ) {
	FS_Seek( f, offset, origin );
}

/*
=============
Sys_RemoveDirTree

Deletes a directory with all its files and subdirectories.
=============
*/
qboolean Sys_RemoveDirTree( const char *dir ) {
	char				path[MAX_OSPATH];
	struct _finddata_t	fileinfo;
	long				handle;
	bool				hasSlash;
	bool				failed;
	int					len;

	len = strlen( dir );
	if ( dir[len - 1] == '\\' || dir[len - 1] == '/' ) {
		hasSlash = true;
	} else {
		hasSlash = false;
	}
	Com_sprintf( path, sizeof( path ), hasSlash ? "%s*" : "%s\\*", dir, fileinfo.name );

	handle = _findfirst( path, &fileinfo );
	if ( handle != -1 ) {
		failed = false;
		do {
			if ( fileinfo.name[0] == '.' && ( !fileinfo.name[1] || ( fileinfo.name[1] == '.' && !fileinfo.name[2] ) ) ) {
				continue;
			}
			Com_sprintf( path, sizeof( path ), hasSlash ? "%s%s" : "%s\\%s", dir, fileinfo.name );
			if ( fileinfo.attrib & _A_SUBDIR ) {
				failed = !Sys_RemoveDirTree( path );
			} else {
				failed = remove( path ) == -1;
			}
			if ( failed ) {
				break;
			}
		} while ( _findnext( handle, &fileinfo ) != -1 );
		_findclose( handle );
		if ( failed ) {
			return qfalse;
		}
	}
	return _rmdir( dir ) != -1 ? qtrue : qfalse;
}

