#include "qbsp.h"
#include "../src/universal/q_parse.h"

typedef struct {
	const char	*name;
	int			flags;
} mapFlag_t;

static const mapFlag_t contentsFlags[] = {
	{ "weaponClip", CONTENTS_DETAIL | CONTENTS_CLIPSHOT | CONTENTS_MISSILECLIP },
	{ "nonColliding", CONTENTS_DETAIL | CONTENTS_NONCOLLIDING },
	{ "detail", CONTENTS_DETAIL },
	{ NULL, 0 }
};

static const mapFlag_t toolFlags[] = {
	{ "splitGeo", 0x100 },
	{ NULL, 0 }
};

/*
================
ParseFlags
================
*/
int ParseFlags( const char **data_p, const char *keyword, const mapFlag_t *table ) {
	int			flags;
	int			i;
	const char	*token;

	token = Com_Parse( data_p );
	if ( strcmp( token, keyword ) ) {
		Com_UngetToken();
		return 0;
	}

	flags = 0;
	for ( ;; ) {
		token = Com_ParseOnLine( data_p );
		if ( !token[0] ) {
			Error( "missing token for '%s'", keyword );
		}
		if ( token[0] == ';' ) {
			break;
		}
		for ( i = 0 ; ; i++ ) {
			if ( !table[i].name ) {
				Error( "'%s' is not a known token for '%s'", token, keyword );
			}
			if ( !strcmp( token, table[i].name ) ) {
				break;
			}
		}
		flags |= table[i].flags;
	}
	return flags;
}

int ParseContentsFlags( const char **data_p ) {
	return ParseFlags( data_p, "contents", contentsFlags );
}

int ParseToolFlags( const char **data_p ) {
	return ParseFlags( data_p, "toolFlags", toolFlags );
}

void BeginMapParse( const char *filename ) {
	Com_BeginParseSession( filename );
	Com_SetSpaceDelimited( qfalse );
	Com_SetParseNegativeNumbers( qtrue );
}

void EndMapParse( void ) {
	Com_EndParseSession();
}
