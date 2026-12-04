//
// start of shared cmdlib stuff
// 


#include "cmdlib.h"
#include "windows.h"
#include "../../src/universal/assertive.h"
#ifdef WIN32
#include <direct.h>
#endif

#define PATHSEPERATOR   '/'

// rad additions
// 11.29.99
PFN_ERR *g_pfnError = NULL;
PFN_PRINTF *g_pfnPrintf = NULL;
PFN_ERR_NUM *g_pfnErrorNum = NULL;
PFN_PRINTF_NUM *g_pfnPrintfNum = NULL;


void Error(const char *pFormat, ...)
{
  if (g_pfnError)
  {
    va_list arg_ptr;
    va_start(arg_ptr, pFormat);
    g_pfnError(pFormat, arg_ptr);
    va_end(arg_ptr);
  }
}

void Printf(const char *pFormat, ...)
{
  if (g_pfnPrintf)
  {
    va_list arg_ptr;
    va_start(arg_ptr, pFormat);
    g_pfnPrintf(pFormat, arg_ptr);
    va_end(arg_ptr);
  }
}

void ErrorNum(int nErr, const char *pFormat, ...)
{
  if (g_pfnErrorNum)
  {
    va_list arg_ptr;
    va_start(arg_ptr, pFormat);
    g_pfnErrorNum(nErr, pFormat, arg_ptr);
    va_end(arg_ptr);
  }
}

void PrintfNum(int nErr, const char *pFormat, ...)
{
  if (g_pfnPrintfNum)
  {
    va_list arg_ptr;
    va_start(arg_ptr, pFormat);
    g_pfnPrintfNum(nErr, pFormat, arg_ptr);
    va_end(arg_ptr);
  }
}

void SetErrorHandler(PFN_ERR pe)
{
  g_pfnError = pe;
}

void SetPrintfHandler(PFN_PRINTF pe)
{
  g_pfnPrintf = pe;
}

void SetErrorHandlerNum(PFN_ERR_NUM pe)
{
  g_pfnErrorNum = pe;
}

void SetPrintfHandler(PFN_PRINTF_NUM pe)
{
  g_pfnPrintfNum = pe;
}

#line 91
// rad end

#define MEM_BLOCKSIZE 4096
#define BASEDIRNAME "maps"

static void* qblockmalloc(int nSize)
{
	void *b;
  // round up to threshold
  int nAllocSize = nSize % MEM_BLOCKSIZE;
  if ( nAllocSize > 0)
  {
    nSize += MEM_BLOCKSIZE - nAllocSize;
  }
	b = malloc(nSize);
	memset (b, 0, nSize);
	return b;
}

void* qmalloc (size_t nSize)
{
	void *b;
	b = malloc(nSize + 1);
	memset (b, 0, nSize);
	return b;
}

/*
================
Q_filelength
================
*/
int Q_filelength (FILE *f)
{
	int		pos;
	int		end;

	pos = ftell (f);
	fseek (f, 0, SEEK_END);
	end = ftell (f);
	fseek (f, pos, SEEK_SET);

	return end;
}


// FIXME: need error handler
FILE *SafeOpenWrite (const char *filename)
{
	FILE	*f;

	f = fopen(filename, "wb");

	if (!f)
  {
		Error ("Error opening %s: %s",filename,strerror(errno));
  }

	return f;
}

FILE *SafeOpenRead (const char *filename)
{
	FILE	*f;

	f = fopen(filename, "rb");

	if (!f)
  {
		Error ("Error opening %s: %s",filename,strerror(errno));
  }

	return f;
}


void SafeRead (FILE *f, void *buffer, int count)
{
	int		countRead;

	assertWithInt( count > 0, count );
	countRead = fread (buffer, 1, count, f);
	if ( countRead != count )
		Error ("File read failure - read %i of %i bytes", countRead, count);
}


void SafeWrite (FILE *f, const void *buffer, int count)
{
	int		countWritten;

	assertWithInt( count >= 0, count );
	countWritten = fwrite (buffer, 1, count, f);
	if ( countWritten != count )
		Error ("File write failure - wrote %i of %i bytes", countWritten, count);
}

/*
==============
LoadFile
==============
*/
int LoadFile (const char *filename, void **bufferptr)
{
	FILE	*f;
	int    length;
	void    *buffer;

  *bufferptr = NULL;
  
  if (filename == NULL || strlen(filename) == 0)
  {
    return -1;
  }

	f = fopen (filename, "rb");
	if (!f)
	{
		return -1;
	}
	length = Q_filelength (f);
	buffer = qblockmalloc (length+1);
	((char *)buffer)[length] = 0;
	SafeRead (f, buffer, length);
	fclose (f);

	*bufferptr = buffer;
	return length;
}


/*
==============
LoadFileNoCrash

returns -1 length if not present
==============
*/
int    LoadFileNoCrash (const char *filename, void **bufferptr)
{
	FILE	*f;
	int    length;
	void    *buffer;

	f = fopen (filename, "rb");
	if (!f)
		return -1;
	length = Q_filelength (f);
	buffer = qmalloc (length+1);
	((char *)buffer)[length] = 0;
	SafeRead (f, buffer, length);
	fclose (f);

	*bufferptr = buffer;
	return length;
}


/*
==============
SaveFile
==============
*/
void    SaveFile (const char *filename, void *buffer, int count)
{
	FILE	*f;

	f = SafeOpenWrite (filename);
	SafeWrite (f, buffer, count);
	fclose (f);
}

void DefaultExtension (char *path, char *extension)
{
	char    *src;
//
// if path doesn't have a .EXT, append extension
// (extension should include the .)
//
	src = path + strlen(path) - 1;

	while (*src != PATHSEPERATOR && src != path)
	{
		if (*src == '.')
			return;                 // it has an extension
		src--;
	}

	strcat (path, extension);
}


void DefaultPath (char *path, char *basepath)
{
	char    temp[128];

	if (path[0] == PATHSEPERATOR)
		return;                   // absolute path location
	strcpy (temp,path);
	strcpy (path,basepath);
	strcat (path,temp);
}

/*
====================
Extract file parts
====================
*/
void ExtractFilePath (const char *path, char *dest)
{
	const char *src;

	src = path + strlen(path) - 1;

//
// back up until a \ or the start
//
	while (src != path && *(src-1) != PATHSEPERATOR)
		src--;

	memcpy (dest, path, src-path);
	dest[src-path] = 0;
}

void ExtractFileName (const char *path, char *dest)
{
	const char *src;

	src = path + strlen(path) - 1;

//
// back up until a \ or the start
//
	while (src != path && *(src-1) != '/' 
		 && *(src-1) != '\\' )
		src--;

	while (*src)
	{
		*dest++ = *src++;
	}
	*dest = 0;
}

void ExtractFileBase (const char *path, char *dest)
{
	const char *src;

	src = path + strlen(path) - 1;

//
// back up until a \ or the start
//
	while (src != path && *(src-1) != '/' 
		 && *(src-1) != '\\' )
		src--;

	while (*src && *src != '.')
	{
		*dest++ = *src++;
	}
	*dest = 0;
}

void ExtractFileExtension (const char *path, char *dest)
{
	const char *src;

	src = path + strlen(path) - 1;

//
// back up until a . or the start
//
	while (src != path && *(src-1) != '.')
		src--;
	if (src == path)
	{
		*dest = 0;	// no extension
		return;
	}

	strcpy (dest,src);
}


void ConvertDOSToUnixName( char *dst, const char *src )
{
	while ( *src )
	{
		if ( *src == '\\' )
			*dst = '/';
		else
			*dst = *src;
		dst++; src++;
	}
	*dst = 0;
}


char* StrDup(char* pStr)
{ 
  if (pStr)
  {
    return strcpy(new char[strlen(pStr)+1], pStr); 
  }
  return NULL;
}

char* StrDup(const char* pStr)
{ 
  if (pStr)
  {
    return strcpy(new char[strlen(pStr)+1], pStr); 
  }
  return NULL;
}

typedef enum { qfalse, qtrue } qboolean;
extern "C" {
int Q_strncasecmp(const char *, const char *, int);
int I_strnicmp(const char *s0, const char *s1, int n);
double I_FloatTime(void);
void SetQdirFromPath( const char *path );
char *ExpandArg(const char *path);
char *ExpandGamePath(const char *path);
char *ExpandPath(const char *path);
void FS_InitToolFilesystem( const char *basepath, const char *game, const char *basegame );
void qprintf( const char *format, ... );
void _printf( const char *format, ... );
void    StripExtension (char *path);

qboolean verbose = qfalse;

char qdir[1024];
char gamedir[1024];
char writedir[1024];
char com_token[1024];

void Swap_Init( void );
void Cvar_Init( void );
void Cvar_Set( const char *var_name, const char *value );
void FS_InitFilesystem( void );
void FS_Shutdown( qboolean closemfp );
void Cvar_Shutdown( void );
void FreeFile( void *buffer );
void ShutdownQ3MapFileSystem( void );

#ifdef WIN32
HWND hwndOut = NULL;
qboolean lookedForServer = qfalse;
UINT wm_BroadcastCommand = -1;
#endif

}

/*
=============
qprintf
=============
*/
void qprintf( const char *format, ... ) {
	va_list argptr;

	if (!verbose)
		return;

	va_start (argptr,format);
	vprintf (format,argptr);
	va_end (argptr);

}

/*
=============
_printf
=============
*/
void _printf( const char *format, ... ) {
	va_list argptr;
  char text[4096];
  ATOM a;

	va_start (argptr,format);
	vsprintf (text, format, argptr);
	va_end (argptr);

  printf(text);

#ifdef WIN32
  if (!lookedForServer) {
    lookedForServer = qtrue;
    hwndOut = FindWindow(NULL, "CoD2Map Process Server");
    if (hwndOut) {
      wm_BroadcastCommand = RegisterWindowMessage( "Q3MPS_BroadcastCommand" );
    }
  }
  if (hwndOut) {
    a = GlobalAddAtom(text);
    PostMessage(hwndOut, wm_BroadcastCommand, 0, (LPARAM)a);
  }
#endif
}

#line 506
/*
=============
PreviousPathComponent

Returns the start of the path component in front of pos, or NULL
=============
*/
char *PreviousPathComponent( char *path, char *pos )
{
	assert( path );

	if ( !pos )
		return NULL;

	assert( pos >= path );
	assert( *pos == '\0' || pos == path || pos[-1] == '/' );

	if ( pos == path )
		return NULL;

	do
	{
		pos--;
	} while ( pos != path && pos[-1] != '/' );

	return pos;
}


/*
=============
ExpandPath
=============
*/
char *ExpandPath(const char *path)
{
	static char full[1024];

	if (path[0] == '/' || path[0] == '\\' || path[1] == ':')
	{
		strcpy(full, path);
		return full;
	}
	sprintf(full, "%s%s", qdir, path);
	return full;
}

/*
=============
ExpandGamePath
=============
*/
char *ExpandGamePath(const char *path)
{
	static char full[1024];

	if (path[0] == '/' || path[0] == '\\' || path[1] == ':')
	{
		strcpy(full, path);
		return full;
	}
	sprintf(full, "%s%s", gamedir, path);
	return full;
}

/*
=============
copystring
=============
*/
char *copystring(const char *s)
{
	char *b;
	b = (char *)malloc(strlen(s) + 1);
	strcpy(b, s);
	return b;
}

/*
================
I_FloatTime
================
*/
double I_FloatTime(void)
{
	time_t t;

	time(&t);
	return t;
}

/*
=============
Q_getwd
=============
*/
void Q_getwd (char *out)
{
	int i = 0;

#ifdef WIN32
	_getcwd (out, 256);
	strcat (out, "\\");
#else
	getcwd (out, 256);
	strcat (out, "/");
#endif
	while (out[i] != 0)
	{
		if (out[i] == '\\')
			out[i] = '/';
		i++;
	}
}

/*
=============
Com_Printf
=============
*/
void Com_Printf( const char *fmt, ... )
{
	va_list argptr;

	va_start( argptr, fmt );
	vprintf( fmt, argptr );
	va_end( argptr );
}

/*
=============
Com_DPrintf
=============
*/
void Com_DPrintf( const char *fmt, ... )
{
}
#include "../../common/q_shared.h"
/*
=============
StripFilename
=============
*/
void    StripFilename (char *path)
{
	int             length;

	length = I_strlen(path)-1;
	while (length > 0 && path[length] != PATHSEPERATOR)
		length--;
	path[length] = 0;
}

/*
=============
StripExtension
=============
*/
void    StripExtension (char *path)
{
	int             length;

	length = I_strlen(path)-1;
	while (length > 0 && path[length] != '.')
	{
		length--;
		if (path[length] == '/')
			return;		// no extension
	}
	if (length)
		path[length] = 0;
}

/*
=============
SetQdirFromPath
=============
*/
void SetQdirFromPath( const char *path )
{
	char	temp[1024];
	int		len;
	int		i;
	int		baseDirLen;
	char	*c;
	char	*gameDirStart;
	const char	*baseDir;

	len = GetFullPathName( path, sizeof( temp ), temp, NULL );
	if ( len <= 0 || len >= sizeof( temp ) )
		Error( "couldn't get full path for '%s'\n", path );
	for ( i = 0; i < len; i++ )
	{
		if ( temp[i] == '\\' )
			temp[i] = '/';
	}

	baseDir = BASEDIRNAME;
	baseDirLen = strlen( baseDir );
	c = temp + strlen( temp );
	for ( ;; )
	{
		c = PreviousPathComponent( temp, c );
		if ( !c )
			Error( "No '%s' in '%s'\n", baseDir, temp );
		if ( !strnicmp( c, baseDir, baseDirLen ) && ( !c[baseDirLen] || c[baseDirLen] == '/' ) )
			break;
	}

	gameDirStart = PreviousPathComponent( temp, c );
	if ( !gameDirStart || gameDirStart == temp )
		Error( "There should be two folders below '%s' in a proper install\n", BASEDIRNAME );

	memcpy( qdir, temp, gameDirStart - temp );
	qdir[gameDirStart - temp] = 0;

	for ( i = 0; gameDirStart[i] != '/' && gameDirStart[i]; i++ )
		gamedir[i] = gameDirStart[i];
	gamedir[i] = '/';
	gamedir[i + 1] = 0;
	qprintf( "gamedir: %s\n", gamedir );

	if ( !writedir[0] )
	{
		strcpy( writedir, gamedir );
	}
	else
	{
		len = strlen( writedir );
		if ( writedir[len - 1] != '/' )
		{
			writedir[len] = '/';
			writedir[len + 1] = 0;
		}
	}
}

/*
=============
ReplaceDirectoryInPath
=============
*/
void ReplaceDirectoryInPath( char *path, const char *find, const char *replace )
{
	char	temp[1024];
	int		findLen;
	int		i;
	char	*c;
	char	*end;

	findLen = strlen( find );
	for ( c = path + strlen( path ) - 1; c != path; c-- )
	{
		if ( !I_strnicmp( c, find, findLen ) )
		{
			end = c + findLen;
			while ( *end && *end != '/' && *end != '\\' )
				end++;
			memset( temp, 0, sizeof( temp ) );
			strncpy( temp, path, c - path );
			strcat( temp, replace );
			strcat( temp, end );
			for ( i = 0; i < strlen( qdir ); i++ )
			{
				if ( temp[i] == '\\' )
					temp[i] = '/';
			}
			strcpy( path, temp );
		}
	}
}


/*
=============
ExpandArg
=============
*/
char *ExpandArg(const char *path)
{
	static char full[1024];

	if (path[0] != '/' && path[0] != '\\' && path[1] != ':')
	{
		Q_getwd(full);
		strcat(full, path);
	}
	else
		strcpy(full, path);
	return full;
}
