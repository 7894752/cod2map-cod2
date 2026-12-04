#include "qbsp.h"
#include "plane_remap.h"
#include "../src/universal/assertive.h"
#include "../common/targetplatform.h"

#define MAX_SWITCHED_LIGHTS 32

float VectorDistance( const vec3_t a, const vec3_t b );
int Q_strcasecmp( const char *s1, const char *s2 );

void EmitLeaf( node_t *node );

/* Forward declarations. */
void EmitLeaf( node_t *node );
void SetCoronaCutoffs( void );
int	EmitShader( const char *shader, int contents );
void SetModelNumbers (void);
void BeginBSPFile( void );
void EndBSPFile( void );
void EmitBrushes ( bspbrush_t *brushes );
void BeginModel( void );
void EndModel( node_t *headnode );
void RemapNodePlanes( const int *planeMap );
void RemapBrushPlanes( const int *planeMap );
void EmitPlanes( void );
int EmitDrawNode_r( node_t *node );

/*
============
EmitShader
============
*/
int	EmitShader( const char *shader, int contents ) {
	int				i;
	shaderInfo_t	*si;

	if ( !shader ) {
		shader = "noshader";
	}

	for ( i = 0 ; i < numShaders ; i++ ) {
		if ( !I_stricmp( shader, dshaders[i].material ) &&
			contents == dshaders[i].contentFlags ) {
			return i;
		}
	}

	if ( i == MAX_MAP_MATERIALS ) {
		Error( "MAX_MAP_MATERIALS" );
	}
	numShaders++;
	strcpy( dshaders[i].material, shader );
	strlwr( dshaders[i].material );

	si = ShaderInfoForShader( shader );
	dshaders[i].surfaceFlags = si->surfaceFlags;
	dshaders[i].contentFlags = contents;

	return i;
}

/*
==================
EmitCollisionAabbs_r
==================
*/
int EmitCollisionAabbs_r( collideBox_t *boxList ) {
	int					count;
	collideBox_t		*box;
	mapDrawSurface_t	*ds;
	CollisionAabbTree	*firstAabb;
	CollisionAabbTree	*aabb;

	firstAabb = &collisionAabbs[collisionAabbCount];
	for ( box = boxList, count = 0; box; box = box->next, count++ ) {
		if ( collisionAabbCount == MAX_MAP_COLLISIONAABBS ) {
			Error( "MAX_MAP_COLLISIONAABBS (%i) exceeded", collisionAabbCount );
		}
		aabb = &collisionAabbs[collisionAabbCount];
		Vec3Avg( box->mins, box->maxs, aabb->origin );
		Vec3Sub( box->maxs, aabb->origin, aabb->halfSize );
		collisionAabbCount++;
	}
	for ( box = boxList, aabb = firstAabb; box; box = box->next, aabb++ ) {
		if ( box->children ) {
			aabb->u.firstChildIndex = collisionAabbCount;
			aabb->childCount = EmitCollisionAabbs_r( box->children );
			aabb->materialIndex = collisionAabbs[aabb->u.firstChildIndex].materialIndex;
		} else {
			aabb->u.partitionIndex = box->partition->index;
			aabb->childCount = 0;
			ds = box->partition->tris->ds;
			aabb->materialIndex = EmitShader( ds->mtlTex->shader, ds->contents );
		}
	}

	return count;
}

/*
==================
EmitLeaf
==================
*/
void EmitLeaf( node_t *node ) {
	dleaf_t		*leaf;
	bspbrush_t	*b;

	if ( numleafs >= MAX_MAP_LEAFS ) Error("MAX_MAP_LEAFS");
	leaf = &dleafs[numleafs];
	numleafs++;
	leaf->cluster = node->cluster;
	leaf->area = node->area;
	leaf->cellIndex = node->cellnum;
	leaf->firstLeafBrush = numleafbrushes;
	for ( b = node->brushlist; b; b = b->next ) {
		if ( b->noBspOutput || b->original->noBspOutput ) {
			continue;
		}
		if ( numleafbrushes >= MAX_MAP_LEAFBRUSHES ) Error("MAX_MAP_LEAFBRUSHES");
		dleafbrushes[numleafbrushes] = b->original->outputNumber;
		numleafbrushes++;
	}
	leaf->numLeafBrushes = numleafbrushes - leaf->firstLeafBrush;
	if ( node->opaque ) {
		leaf->firstCollAabbIndex = 0;
		leaf->collAabbCount = 0;
	} else {
		leaf->firstCollAabbIndex = collisionAabbCount;
		leaf->collAabbCount = EmitCollisionAabbs_r( node->collideBoxList );
	}
}

/*
============
EmitDrawNode_r
============
*/
int EmitDrawNode_r( node_t *node ) {
	dnode_t *n;
	int i;

	if ( node->planenum == PLANENUM_LEAF ) {
		EmitLeaf( node );
		return -numleafs;
	}
	if ( numnodes == MAX_MAP_NODES ) {
		Error( "MAX_MAP_NODES" );
	}
	n = &dnodes[numnodes];
	numnodes++;
	VectorCopy( node->mins, n->mins );
	VectorCopy( node->maxs, n->maxs );
	if ( node->planenum & 1 ) {
		Error( "WriteDrawNodes_r: odd planenum" );
	}
	n->planeNum = node->planenum;
	mapplanes[n->planeNum].used = qtrue;
	for ( i = 0; i < 2; i++ ) {
		if ( node->children[i]->planenum == PLANENUM_LEAF ) {
			n->children[i] = -( numleafs + 1 );
			EmitLeaf( node->children[i] );
		} else {
			n->children[i] = numnodes;
			EmitDrawNode_r( node->children[i] );
		}
	}
	return n - dnodes;
}

#line 230
/*
=============
RemapNodePlanes
=============
*/
void RemapNodePlanes( const int *planeMap ) {
	int i;

	for ( i = 0; i < numnodes; i++ ) {
		if ( dnodes[i].planeNum >= 0 ) {
			assert( dnodes[i].planeNum >= 0 && dnodes[i].planeNum < nummapplanes );
			assert( planeMap[dnodes[i].planeNum] >= 0 && planeMap[dnodes[i].planeNum] < numplanes );
			dnodes[i].planeNum = planeMap[dnodes[i].planeNum];
		}
	}
}

/*
============
SetModelNumbers
============
*/
void SetModelNumbers (void)
{
	int		i;
	int		models;
	char	value[10];

	models = 1;
	for ( i=1 ; i<num_entities ; i++ ) {
		if ( entities[i].brushes || entities[i].patches ) {
			sprintf ( value, "*%i", models );
			models++;
			SetKeyValue (&entities[i], "model", value);
		}
	}

}

/*
=============
SetCoronaCutoffs
=============
*/
void SetCoronaCutoffs( void )
{
	int i, j;
	entity_t *ent, *ent2;
	const char *value;

	for ( i = 1; i < num_entities; i++ )
	{
		j = 1;
		ent = &entities[i];
		value = ValueForKey( ent, "classname" );
		if ( I_stricmp( value, "corona" ) )
			continue;
		value = ValueForKey( ent, "zcutoff" );
		if ( value && value[0] )
			continue;
		for ( ; j < num_entities; j++ )
		{
			ent2 = &entities[j];
			value = ValueForKey( ent2, "classname" );
			if ( I_stricmp( value, "misc_model" ) || Vec3Distance( ent->origin, ent2->origin ) > 8 )
				continue;
			value = ValueForKey( ent2, "model" );
			if ( !I_stricmp( value, "xmodel/hangingutillight" ) || !I_stricmp( value, "xmodel/light_ind_ceiling2on" ) )
			{
				SetKeyValue( ent, "zcutoff", "-0.15" );
				SetKeyValue( ent, "zfadeout", "-0.25" );
			}
			break;
		}
	}
}

/*
==================
BeginBSPFile
==================
*/
void BeginBSPFile( void ) {
	// these values may actually be initialized
	// if the file existed when loaded, so clear them explicitly
	nummodels = 0;
	numnodes = 0;
	numbrushsides = 0;
	numleafsurfaces = 0;
	numleafbrushes = 0;

	// leave leaf 0 as an error, because leafs are referenced as
	// negative number nodes
	numleafs = 1;
}

#line 346
/*
============
EndBSPFile
============
*/
void EndBSPFile( void ) {
	char	path[1024];

	EmitPlanes ();
	UnparseEntities ();
	OptimizeTriangleSurfaces ();

	// write the map
	sprintf( path, "%s%s", source, GetBspExtension() );
	_printf( "Writing %s\n", path );
	assert( targetPlatform );
	WriteBSPFile( path, targetPlatform->littleEndian );
}

#line 370
/*
=============
RemapBrushPlanes
=============
*/
void RemapBrushPlanes( const int *planeMap )
{
	int i, j;
	dbrushside_t *cp;

	assert( planeMap );

	cp = dbrushsides;
	for ( i = 0; i < numbrushes; i++ )
	{
		// the first six sides are axial and store a distance instead of a plane
		cp += 6;
		for ( j = 6; j < dbrushes[i].numSides; cp++, j++ )
		{
			assert( cp->u.planeNum >= 0 && cp->u.planeNum < nummapplanes );
			assert( planeMap[cp->u.planeNum] >= 0 && planeMap[cp->u.planeNum] < numplanes );
			cp->u.planeNum = planeMap[cp->u.planeNum];
		}
	}
}


/*
============
EmitBrushes
============
*/
void EmitBrushes ( bspbrush_t *brushes ) {
	int				j;
	int				firstSide;
	int				sideNum;
	dbrush_t		*db;
	bspbrush_t		*b;
	dbrushside_t	*cp;
	plane_t			*plane;

	for ( b = brushes ; b ; b = b->next ) {
		if ( b->noBspOutput || b->original->noBspOutput ) {
			continue;
		}

		assert( b->collisionSideCount >= 6 );

		if ( numbrushes == MAX_MAP_BRUSHES ) {
			Error( "MAX_MAP_BRUSHES" );
		}
		b->outputNumber = numbrushes;
		db = &dbrushes[numbrushes];
		numbrushes++;

		db->shaderNum = EmitShader( b->contentShader->shader, b->contents );
		db->numSides = 0;
		firstSide = numbrushsides;

		for ( j = 0 ; j < b->collisionSideCount ; j++ ) {
			if ( numbrushsides == MAX_MAP_BRUSHSIDES ) {
				Error( "MAX_MAP_BRUSHSIDES " );
			}

			cp = &dbrushsides[numbrushsides];
			sideNum = numbrushsides - firstSide;
			plane = &mapplanes[b->collisionSides[j].planenum];
			db->numSides++;
			numbrushsides++;

			if ( sideNum < 6 ) {
				assert( plane->normal[sideNum >> 1] == (sideNum & 1) ? 1 : -1 );
				if ( sideNum & 1 ) {
					cp->u.planeDist = plane->dist;
				}
				else {
					cp->u.planeDist = -plane->dist;
				}
			}
			else {
				plane->used = qtrue;
				cp->u.planeNum = b->collisionSides[j].planenum;
			}

			cp->shaderNum = EmitShader( b->collisionSides[j].shaderInfo->shader, b->contents );
		}

#line 455
		assert( db->numSides >= 6 );
#line 457
	}
}

/*
==================
BeginModel
==================
*/
void BeginModel( void ) {
	dmodel_t	*mod;
	bspbrush_t	*b;
	entity_t	*e;
	vec3_t		mins, maxs;
	parseMesh_t	*p;
	int			i;

	if ( nummodels == MAX_MAP_MODELS ) {
		Error( "MAX_MAP_MODELS" );
	}
	mod = &dmodels[nummodels];

	//
	// bound the brushes
	//
	e = &entities[entity_num];

	ClearBounds (mins, maxs);
	for ( b = e->brushes ; b ; b = b->next ) {
		if ( !b->sideCount ) {
			continue;	// not a real brush (origin brush, etc)
		}
		AddPointToBounds (b->mins, mins, maxs);
		AddPointToBounds (b->maxs, mins, maxs);
	}

	for ( p = e->patches ; p ; p = p->next ) {
		for ( i = 0 ; i < p->mesh.width * p->mesh.height ; i++ ) {
			AddPointToBounds( p->mesh.verts[i].xyz, mins, maxs );
		}
	}

	Vec3Copy(mins, mod->mins);
	Vec3Copy(maxs, mod->maxs);

	mod->firstSurface = numTriangleSurfaces;
	mod->firstCollAabbIndex = collisionAabbCount;
	mod->firstBrush = numbrushes;
}

/*
==================
EndModel
==================
*/
void EndModel( node_t *headnode ) {
	dmodel_t	*mod;
	dleaf_t		*leaf;

	qprintf ("--- EndModel ---\n");

	EmitBrushes( entities[entity_num].brushes );
	leaf = &dleafs[numleafs];
	mod = &dmodels[nummodels];
	EmitDrawNode_r (headnode);
	mod->numSurfaces = numTriangleSurfaces - mod->firstSurface;
	mod->collAabbCount = leaf->collAabbCount;
	mod->numBrushes = numbrushes - mod->firstBrush;

	nummodels++;
}

/*
============
EmitPlanes

There is no oportunity to discard planes, because all of the original
brushes will be saved in the map.
============
*/
void EmitPlanes( void ) {
	int i;
	int *planeMap;
	dplane_t *dp;
	plane_t *mp;

	planeMap = malloc( nummapplanes * sizeof( *planeMap ) );
	mp = mapplanes;
	for ( i = 0; i < nummapplanes; i++, mp++ ) {
		if ( !mapplanes[i].used ) {
			planeMap[i] = -1;
			continue;
		}
		planeMap[i] = numplanes;
		dp = &dplanes[numplanes];
		Vec3Copy( mp->normal, dp->normal );
		dp->dist = mp->dist;
		numplanes++;
	}

	RemapNodePlanes( planeMap );
	RemapBrushPlanes( planeMap );
	RemapPortalPlanes( planeMap );
	RemapOccluderPlanes( planeMap );
	free( planeMap );
}

