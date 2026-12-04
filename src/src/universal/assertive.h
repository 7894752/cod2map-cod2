/*
===========================================================================
cod2map (Call of Duty 2 tools, 2006) - assertion support (universal/assertive).

Every assert site owns a static "ignore" flag: MyAssertHandler returns 0 to break
into the debugger, 2 to ignore this assert from now on.
===========================================================================
*/

#ifndef __ASSERTIVE_H__
#define __ASSERTIVE_H__

#ifdef __cplusplus
extern "C" {
#endif

int MyAssertHandler( const char *expr, const char *filename, int line, int type, int fatal );
char *va( const char *format, ... );
extern int alwaysfails;
__declspec(dllimport) void __stdcall DebugBreak( void );

#ifdef __cplusplus
}
#endif

#define ASSERT_HANDLER( msg, type ) \
	{ \
		static char ignoreAssert = 0; \
		if ( !ignoreAssert ) \
		{ \
			switch ( MyAssertHandler( msg, __FILE__, __LINE__, type, 1 ) ) \
			{ \
			case 2: \
				ignoreAssert = 1; \
				break; \
			case 0: \
				DebugBreak(); \
				break; \
			} \
		} \
	}

#undef assert
#define assert( expr ) \
	if ( !(expr) ) ASSERT_HANDLER( #expr, 0 )

#define assertMsg( expr, msg ) \
	if ( !(expr) ) ASSERT_HANDLER( va( "%s\n\t%s", #expr, msg ), 0 )

#define sanityCheck( expr ) \
	if ( !(expr) ) ASSERT_HANDLER( #expr, 1 )

#define sanityCheckMsg( expr, msg ) \
	if ( !(expr) ) ASSERT_HANDLER( va( "%s\n\t%s", #expr, msg ), 1 )

#define assertWithInt_( expr, value ) \
	if ( !expr ) ASSERT_HANDLER( va( "%s\n\t(" #value ") = %i", #expr, value ), 0 )
#define assertWithInt( expr, value )	assertWithInt_( (expr), value )

#define assertWithFloat_( expr, value ) \
	if ( !expr ) ASSERT_HANDLER( va( "%s\n\t(" #value ") = %g", #expr, value ), 0 )
#define assertWithFloat( expr, value )	assertWithFloat_( (expr), value )

#define sanityCheckWithInt_( expr, value ) \
	if ( !expr ) ASSERT_HANDLER( va( "%s\n\t(" #value ") = %i", #expr, value ), 1 )
#define sanityCheckWithInt( expr, value )	sanityCheckWithInt_( (expr), value )

#define sanityCheckWithFloat_( expr, value ) \
	if ( !expr ) ASSERT_HANDLER( va( "%s\n\t(" #value ") = %g", #expr, value ), 1 )
#define sanityCheckWithFloat( expr, value )	sanityCheckWithFloat_( (expr), value )

#define assertFail( msg ) \
	if ( !alwaysfails ) ASSERT_HANDLER( msg, 0 )

#define sanityCheckFail( msg ) \
	if ( !alwaysfails ) ASSERT_HANDLER( msg, 1 )

#define ARRAY_COUNT( array ) (sizeof(array) / (sizeof(array[0]) * (sizeof(array) != 4 || sizeof(array[0]) <= 4)))

#endif
