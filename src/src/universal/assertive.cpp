#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "assertive.h"
int marker_assertive;
void Com_Printf( const char *format, ... );

void OutOfMemory( const char *file, int line );

#define CHECK_ALLOC( p ) \
	if ( !( p ) ) \
		OutOfMemory( __FILE__, __LINE__ )

enum AssertOccurance
{
	ASSERT_FIRST_OCCURANCE,
	ASSERT_RECURSIVE_OCCURANCE,
};

static char lineBuffer[0x8000];
static char modulePath[MAX_PATH];
static char message[4096] = { 0 };

int alwaysfails = 0;

static bool shouldQuitOnError = false;
static bool inAssert = false;
static void ( *AssertCallback )( const char *message ) = NULL;

void FixWindowsDesktop()
{
	HWND hwndDesktop;
	HDC hdc;
	WORD ramp[3][256];
	WORD i;

	ChangeDisplaySettingsA( NULL, 0 );
	hwndDesktop = GetDesktopWindow();
	hdc = GetDC( hwndDesktop );
	for ( i = 0; i < 256; i++ )
	{
		ramp[0][i] = 257 * i;
		ramp[1][i] = 257 * i;
		ramp[2][i] = 257 * i;
	}
	SetDeviceGammaRamp( hdc, ramp );
	ReleaseDC( hwndDesktop, hdc );
}

struct LineAddress
{
	const char *file;
	unsigned address;
	int number;
	LineAddress *next;

	LineAddress( LineAddress *head )
	{
		next = head;
	}

	~LineAddress()
	{
		delete next;
	}
};

struct FunctionAddress
{
	const char *object;
	unsigned address;
	const char *name;
	FunctionAddress *next;

	FunctionAddress( FunctionAddress *head )
	{
		next = head;
	}

	~FunctionAddress()
	{
		delete next;
	}
};

struct StringInfo
{
	char *string;
	int hash;
	StringInfo *next;

	StringInfo( const char *source, int sourceHash, StringInfo *head );

	~StringInfo()
	{
		delete next;
		delete string;
	}
};

struct MapFileInfo
{
	const char *name;
	unsigned base;
	unsigned end;
	LineAddress *lines;
	FunctionAddress *symbols;
	StringInfo *strings[256];
	unsigned index;
	MapFileInfo *next;

	MapFileInfo()
	{
		name = 0;
		base = 0;
		end = 0;
		lines = 0;
		symbols = 0;
		next = 0;
		memset( strings, 0, sizeof( strings ) );
	}

	~MapFileInfo()
	{
		delete next;
		delete name;
		delete symbols;
		delete lines;
		for ( index = 0; index < 256; index++ )
			delete strings[index];
	}
};

static MapFileInfo *moduleList = NULL;
static int lastAssertType = 0;

StringInfo::StringInfo( const char *source, int sourceHash, StringInfo *head )
{
	next = head;
	string = new char[strlen( source ) + 1];
#line 242
	CHECK_ALLOC( string );
	strcpy( string, source );
	hash = sourceHash;
}

static int GetStringHash( const char *string )
{
	int hash;

	hash = 0;
	for ( ; *string; string++ )
		hash = hash * 31337 + *string;
	return hash;
}

static const char *GetString( MapFileInfo *module, const char *string )
{
	StringInfo *entry;
	int hash;
	int index;

	hash = GetStringHash( string );
	index = hash & 255;
	for ( entry = module->strings[index]; entry; entry = entry->next )
	{
		if ( entry->hash == hash && !strcmp( entry->string, string ) )
			return entry->string;
	}
	module->strings[index] = new StringInfo( string, hash, module->strings[index] );
#line 341
	CHECK_ALLOC( module->strings[index] );
	return module->strings[index]->string;
}

static void ParseError( const char *message )
{
	MessageBoxA( 0, message, ".map parse error", MB_ICONERROR );
}

static bool ReadLine( char *buffer, int size, FILE *f, bool eofIsError )
{
	if ( fgets( buffer, size, f ) )
		return true;
	if ( eofIsError )
		ParseError( "Unexpected end-of-file parsing .map file" );
	return false;
}

static bool SkipLines( int count, char *buffer, int size, FILE *f, bool eofIsError )
{
	int i;

	for ( i = 0; i < count; i++ )
	{
		if ( !ReadLine( buffer, size, f, true ) )
			return false;
	}
	return true;
}

static bool ParseMapFile( FILE *f, MapFileInfo *module, unsigned base )
{
	char objectName[1024];
	char symbolName[1024];
	int preferredLoad;
	int segment, offset, length;
	int lineNumber[4], lineSegment[4], lineOffset[4];
	int count, i, k;
	const char *file;
	char *p, *end;
	lineBuffer[sizeof( lineBuffer ) - 1] = 0;
	do
	{
		if ( !ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
			return false;
	} while ( sscanf( lineBuffer, " Preferred load address is %x\r\n", &preferredLoad ) != 1 );
	module->base = base;
	if ( !SkipLines( 2, lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
		return false;
	// segments
	while ( ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
	{
		if ( !strcmp( lineBuffer, "\r\n" ) )
			goto publics;
		if ( sscanf( lineBuffer, "%x:%x %xH %s %s", &segment, &offset, &length, symbolName, objectName ) != 5 )
		{
			ParseError( "Unknown line format in the segments section" );
			return false;
		}
		if ( segment == 1 )
		{
			unsigned segmentEnd = offset + length;
			segmentEnd += base + 0x1000;
			if ( module->end < segmentEnd )
				module->end = segmentEnd;
		}
	}
	return false;
publics:
	// public symbols
	do
	{
		if ( !ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
			return false;
	} while ( !strstr( lineBuffer, "Publics by Value" ) );
	if ( !SkipLines( 1, lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
		return false;
	for ( ;; )
	{
		if ( !ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
			return false;
		if ( !strcmp( lineBuffer, "\r\n" ) )
			goto statics;
		if ( sscanf( lineBuffer, "%x:%x %s %x", &segment, &offset, symbolName, &length ) != 4 )
		{
			ParseError( "Unknown line format in the public symbols section" );
			return false;
		}
		p = strrchr( lineBuffer, ' ' );
		if ( !p || sscanf( p + 1, "%s", objectName ) != 1 )
		{
			ParseError( "Couldn't parse file name in the public symbols section" );
			return false;
		}
		module->symbols = new FunctionAddress( module->symbols );
#line 492
		CHECK_ALLOC( module->symbols );
		module->symbols->object = GetString( module, objectName );
		module->symbols->address = length - preferredLoad + base;
		module->symbols->name = GetString( module, symbolName );
	}
statics:
	if ( !SkipLines( 2, lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
		return false;
	if ( !ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
		return false;
	if ( !strcmp( lineBuffer, " Static symbols\r\n" ) )
	{
		if ( !SkipLines( 1, lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
			return false;
		while ( ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, false ) )
		{
			if ( !lineBuffer[0] || !strcmp( lineBuffer, "\r\n" ) )
				break;
			if ( sscanf( lineBuffer, "%x:%x %s %x", &segment, &offset, symbolName, &length ) != 4 )
			{
				ParseError( "Unknown line format in the static symbols section" );
				return false;
			}
			p = strrchr( lineBuffer, ' ' );
			if ( !p || sscanf( p + 1, "%s", objectName ) != 1 )
			{
				ParseError( "Couldn't parse file name in the static symbols section" );
				return false;
			}
			module->symbols = new FunctionAddress( module->symbols );
#line 533
			CHECK_ALLOC( module->symbols );
			module->symbols->object = GetString( module, objectName );
			module->symbols->address = length;
			module->symbols->name = GetString( module, symbolName );
		}
	}
	// line numbers
	for ( ;; )
	{
		if ( !ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, false ) )
			return true;
		if ( strncmp( lineBuffer, "Line numbers for ", 17 ) )
		{
			ParseError( "Expected line number section" );
			return false;
		}
		p = strchr( lineBuffer, '(' );
		if ( !p )
		{
			ParseError( "Couldn't find '(' for the name of the source file in line number section" );
			return false;
		}
		end = strchr( p, ')' );
		if ( !end )
		{
			ParseError( "Couldn't find ')' for the name of the source file in line number section" );
			return false;
		}
		strncpy( objectName, p + 1, end - p - 1 );
		objectName[end - p - 1] = 0;
		file = GetString( module, objectName );
		if ( !SkipLines( 1, lineBuffer, sizeof( lineBuffer ) - 1, f, true ) )
			return false;
		while ( ReadLine( lineBuffer, sizeof( lineBuffer ) - 1, f, false ) )
		{
			if ( !lineBuffer[0] || !strcmp( lineBuffer, "\r\n" ) )
				break;
			count = sscanf( lineBuffer, "%i %x:%x %i %x:%x %i %x:%x %i %x:%x\r\n",
				&lineNumber[0], &lineSegment[0], &lineOffset[0],
				&lineNumber[1], &lineSegment[1], &lineOffset[1],
				&lineNumber[2], &lineSegment[2], &lineOffset[2],
				&lineNumber[3], &lineSegment[3], &lineOffset[3] );
			if ( count % 3 != 0 || count / 3 <= 0 )
			{
				ParseError( "unknown line format in the line number section" );
				return false;
			}
			if ( count > 0 )
			{
				i = 0;
				k = 0;
				do
				{
					module->lines = new LineAddress( module->lines );
#line 597
					CHECK_ALLOC( module->lines );
					module->lines->file = file;
					module->lines->address = lineOffset[k] + base + 0x1000;
					module->lines->number = lineNumber[k];
					i += 3;
					k++;
				} while ( i < count );
			}
		}
	}
}

static unsigned GetModuleBase( const char *mapName )
{
	char name[MAX_PATH];
	int length, i;
	HMODULE module;

	length = strlen( mapName );
	for ( i = length - 1; i >= 0; i-- )
	{
		if ( mapName[i] == '.' || mapName[i] == '/' || mapName[i] == '\\' )
		{
			if ( i >= 0 && mapName[i] == '.' )
				length = i;
			break;
		}
	}
	memcpy( name, mapName, length );
	strcpy( name + length, ".exe" );
	module = GetModuleHandleA( name );
	if ( !module )
	{
		strcpy( name + length, ".dll" );
		module = GetModuleHandleA( name );
	}
	return (unsigned)module;
}

static void LoadMapFilesForDir( const char *dir )
{
	char pattern[2048];
	char path[2048];
	char moduleName[2048];
	WIN32_FIND_DATA findData;
	HANDLE handle;
	FILE *f;
	MapFileInfo *module, *m;
	unsigned base;
	int length;

	if ( *dir )
		sprintf( pattern, "%s\\*.map", dir );
	else
		strcpy( pattern, "*.map" );
	handle = FindFirstFileA( pattern, &findData );
	if ( handle == INVALID_HANDLE_VALUE )
		return;
	do
	{
		base = GetModuleBase( findData.cFileName );
		if ( !base )
			continue;
		strcpy( moduleName, findData.cFileName );
		length = strlen( moduleName );
		moduleName[length - 4] = 0;
		for ( m = moduleList; m; m = m->next )
		{
			if ( !stricmp( m->name, moduleName ) )
				goto nextFile;
		}
		if ( *dir )
			sprintf( path, "%s\\%s", dir, findData.cFileName );
		else
			strcpy( path, findData.cFileName );
		f = fopen( path, "rb" );
		if ( f )
		{
			module = new MapFileInfo;
#line 719
			CHECK_ALLOC( module );
			if ( ParseMapFile( f, module, base ) )
			{
				module->name = GetString( module, moduleName );
				module->next = moduleList;
				moduleList = module;
			}
			else
			{
				delete module;
			}
			fclose( f );
		}
nextFile:
		;
	} while ( FindNextFileA( handle, &findData ) );
	FindClose( handle );
}

static void LoadMapFiles()
{
	LoadMapFilesForDir( "" );
}

static int GetInfoForAddress( char *out, unsigned address, bool *stop )
{
	const char * const unknownModuleName = "<unknown module>";
	const char *moduleName, *functionName;
	FunctionAddress *bestSymbol, *symbol;
	LineAddress *bestLine, *line;
	MapFileInfo *module;
	char name[1024];
	char *p, *file;
	int length;

	*stop = false;
	bestSymbol = 0;
	moduleName = unknownModuleName;
	bestLine = 0;
	for ( module = moduleList; module; module = module->next )
	{
		if ( address >= module->base && address < module->end )
		{
			moduleName = module->name;
			for ( symbol = module->symbols; symbol; symbol = symbol->next )
			{
				if ( symbol->address <= address && ( !bestSymbol || bestSymbol->address < symbol->address ) )
					bestSymbol = symbol;
			}
			for ( line = module->lines; line; line = line->next )
			{
				if ( line->address <= address && ( !bestLine || bestLine->address < line->address ) )
					bestLine = line;
			}
			break;
		}
	}
	length = sprintf( out, "%s:\t", moduleName );
	p = out + length;
	if ( bestSymbol )
	{
		functionName = bestSymbol->name;
		if ( *functionName == '_' || *functionName == '?' )
			functionName++;
		strcpy( name, functionName );
		file = strchr( name, '@' );
		if ( file )
			*file = 0;
		functionName = name;
		if ( !strcmp( name, "WinMain" ) || !strcmp( name, "main" ) )
			*stop = true;
	}
	else
	{
		functionName = "<unknown function>";
		*stop = true;
	}
	if ( bestLine )
	{
		file = strrchr( bestLine->file, '\\' );
		if ( file )
			file++;
		else
			file = (char *)bestLine->file;
		length = sprintf( p, "%s\t\t...%s, line %i", functionName, file, bestLine->number );
	}
	else if ( bestSymbol )
	{
		file = strrchr( bestSymbol->object, '\\' );
		if ( file )
			file++;
		else
			file = (char *)bestSymbol->object;
		length = sprintf( p, "%s\t\t...%s", functionName, file );
	}
	else
	{
		length = sprintf( p, "%s", functionName );
	}
	p += length;
	return ( p - out ) + sprintf( p, "\n" );
}

int DoStackTrace( char *buffer, int maxFrames, int skipFrames )
{
	unsigned *frame;
	unsigned address;
	char *out;
	bool stop;
	int i;

	LoadMapFiles();
	__asm mov frame, ebp
	out = buffer;
	stop = false;
	for ( i = 0; i < maxFrames + skipFrames; i++ )
	{
		__asm
		{
			mov ecx, frame
			mov eax, [ecx]
			mov frame, eax
			mov eax, [ecx + 4]
			mov address, eax
		}
		if ( i >= skipFrames )
		{
			out += GetInfoForAddress( out, address - 5, &stop );
			if ( stop )
				break;
		}
	}
	return out - buffer;
}

void RestoreWindow()
{
}

void SetAssertCallbackHandler( void ( *callback )( const char *message ) )
{
	AssertCallback = callback;
}

static void CopyMessageToClipboard()
{
	HGLOBAL global;
	char *text;

	if ( OpenClipboard( GetDesktopWindow() ) )
	{
		EmptyClipboard();
		global = GlobalAlloc( GMEM_MOVEABLE, strlen( message ) + 1 );
		if ( global )
		{
			text = (char *)GlobalLock( global );
			if ( text )
			{
				strcpy( text, message );
				GlobalUnlock( global );
				SetClipboardData( CF_TEXT, global );
			}
		}
		CloseClipboard();
	}
}

static int AssertNotify( int type, AssertOccurance occurance )
{
	const char *title;

	if ( AssertCallback )
		AssertCallback( message );
	switch ( type )
	{
	case 0:
		title = "ASSERTION FAILURE... (this text is on the clipboard)";
		break;
	case 1:
		title = "SANITY CHECK FAILURE... (this text is on the clipboard)";
		break;
	default:
		title = "INTERNAL ERROR";
		break;
	}
	switch ( MessageBoxA( 0, message, title, MB_OKCANCEL | MB_ICONERROR | MB_TASKMODAL | MB_SETFOREGROUND ) )
	{
	case IDOK:
		if ( occurance == ASSERT_RECURSIVE_OCCURANCE )
			break;
		ExitProcess( -1 );
	}
	return 0;
}

static void BuildAssertMessage( char *buffer, const char *expression, const char *file, int line, int skipFrames )
{
	char unknown[] = "<unknown>";
	char *end;

	if ( !file )
		file = unknown;
	if ( !expression )
		expression = unknown;
	if ( !GetModuleFileNameA( 0, modulePath, sizeof( modulePath ) ) )
		strcpy( modulePath, "<unknown application>" );
	end = buffer + sprintf( buffer, "Expression:\n\t%s\n\nModule:\t%s\nFile:\t%s\nLine:\t%d\n\n", expression, modulePath, file, line );
	DoStackTrace( end, 32, skipFrames + 1 );
}

int MyAssertHandler( const char *expression, const char *file, int line, int type, int skipFrames )
{
	if ( inAssert )
	{
		CopyMessageToClipboard();
		AssertNotify( lastAssertType, ASSERT_RECURSIVE_OCCURANCE );
		BuildAssertMessage( message, expression, file, line, skipFrames );
		Com_Printf( "ASSERTBEGIN - ( Recursive assert )---------------------------------------------\n" );
		Com_Printf( message );
		Com_Printf( "ASSERTEND - ( Recursive assert ) ----------------------------------------------\n\n" );
		exit( -1 );
	}
	lastAssertType = type;
	inAssert = true;
	BuildAssertMessage( message, expression, file, line, skipFrames );
	Com_Printf( "ASSERTBEGIN -------------------------------------------------------------------\n" );
	Com_Printf( message );
	Com_Printf( "ASSERTEND ---------------------------------------------------------------------\n" );
	shouldQuitOnError = false;
	CopyMessageToClipboard();
	AssertNotify( type, ASSERT_FIRST_OCCURANCE );
	inAssert = false;
	return 0;
}

void RefreshQuitOnErrorCondition()
{
	shouldQuitOnError = false;
}

bool QuitOnError()
{
	RefreshQuitOnErrorCondition();
	return shouldQuitOnError;
}

void OutOfMemory( const char *file, int line )
{
	Com_Printf( "Out of memory: filename '%s', line %d\n", file, line );
	exit( -1 );
}
