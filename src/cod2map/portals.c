#include "qbsp.h"
#include "../src/universal/com_math.h"
#include "../src/universal/assertive.h"
#include "../common/q_shared.h"

int		c_active_portals;
int		c_peak_portals;
int		c_boundary;
int		c_boundary_sides;

/*
===========
AllocPortal
===========
*/
portal_t *AllocPortal (void)
{
	portal_t	*p;
	
	if (numthreads == 1)
		c_active_portals++;
	if (c_active_portals > c_peak_portals)
		c_peak_portals = c_active_portals;
	
	p = malloc (sizeof(portal_t));
	memset (p, 0, sizeof(portal_t));
	
	return p;
}

/*
=============
FreePortal
=============
*/
void FreePortal (portal_t *p)
{
	if (p->winding)
		FreeWinding (p->winding);
	if (numthreads == 1)
		c_active_portals--;
	free (p);
}

//==============================================================

/*
=============
Portal_Passable

Returns true if the portal has non-opaque leafs on both sides
=============
*/
qboolean Portal_Passable(portal_t *p) {
	if (!p->onnode) {
		return qfalse;	// to global outsideleaf
	}

	if (p->nodes[0]->planenum != PLANENUM_LEAF
		|| p->nodes[1]->planenum != PLANENUM_LEAF) {
		Error ("Portal_EntityFlood: not a leaf");
	}

	if ( !p->nodes[0]->opaque && !p->nodes[1]->opaque ) {
		return qtrue;
	}

	return qfalse;
}


//=============================================================================

int		c_tinyportals;

/*
=============
AddPortalToNodes
=============
*/
void AddPortalToNodes (portal_t *p, node_t *front, node_t *back)
{
	if (p->nodes[0] || p->nodes[1])
		Error ("AddPortalToNode: allready included");

	p->nodes[0] = front;
	p->next[0] = front->portals;
	front->portals = p;
	
	p->nodes[1] = back;
	p->next[1] = back->portals;
	back->portals = p;
}


/*
=============
RemovePortalFromNode
=============
*/
void RemovePortalFromNode (portal_t *portal, node_t *l)
{
	portal_t	**pp, *t;
	
// remove reference to the current portal
	pp = &l->portals;
	while (1)
	{
		t = *pp;
		if (!t)
			Error ("RemovePortalFromNode: portal not in leaf");	

		if ( t == portal )
			break;

		if (t->nodes[0] == l)
			pp = &t->next[0];
		else if (t->nodes[1] == l)
			pp = &t->next[1];
		else
			Error ("RemovePortalFromNode: portal not bounding leaf");
	}
	
	if (portal->nodes[0] == l)
	{
		*pp = portal->next[0];
		portal->nodes[0] = NULL;
	}
	else if (portal->nodes[1] == l)
	{
		*pp = portal->next[1];	
		portal->nodes[1] = NULL;
	}
}

//============================================================================

/*
=============
PrintPortal
=============
*/
void PrintPortal (portal_t *p)
{
	int			i;
	winding_t	*w;
	
	w = p->winding;
	for (i=0 ; i<w->numpoints ; i++)
		_printf ("(%5.0f,%5.0f,%5.0f)\n",w->p[i][0]
		, w->p[i][1], w->p[i][2]);
}

/*
================
MakeHeadnodePortals

The created portals will face the global outside_node
================
*/
#define	SIDESPACE	8
/*
================
MakeHeadnodePortals

The created portals will face the global outside_node
================
*/
void MakeHeadnodePortals (tree_t *tree)
{
	vec3_t		bounds[2];
	int			i, j, n;
	portal_t	*p, *portals[6];
	plane_t		bplanes[6], *pl;
	node_t *node;

	node = tree->headnode;

// pad with some space so there will never be null volume leafs
	for (i=0 ; i<3 ; i++)
	{
		bounds[0][i] = tree->mins[i] - SIDESPACE;
		bounds[1][i] = tree->maxs[i] + SIDESPACE;
		if ( bounds[0][i] >= bounds[1][i] ) {
			Error( "Backwards tree volume.\nThis usually means there are no structural brushes.\n" );
		}
	}
	
	tree->outside_node.planenum = PLANENUM_LEAF;
	tree->outside_node.brushlist = NULL;
	tree->outside_node.portals = NULL;
	tree->outside_node.opaque = qfalse;

	for (i=0 ; i<3 ; i++)
		for (j=0 ; j<2 ; j++)
		{
			n = j*3 + i;

			p = AllocPortal ();
			portals[n] = p;
			
			pl = &bplanes[n];
			memset (pl, 0, sizeof(*pl));
			if (j)
			{
				pl->normal[i] = -1;
				pl->dist = -bounds[j][i];
			}
			else
			{
				pl->normal[i] = 1;
				pl->dist = bounds[j][i];
			}
			p->plane = *pl;
			p->winding = BaseWindingForPlane (pl->normal, pl->dist);
			AddPortalToNodes (p, node, &tree->outside_node);
		}
		
// clip the basewindings by all the other planes
	for (i=0 ; i<6 ; i++)
	{
		for (j=0 ; j<6 ; j++)
		{
			if (j == i)
				continue;
			ChopWindingInPlace (&portals[i]->winding, bplanes[j].normal, bplanes[j].dist, ON_EPSILON);
		}
	}
}

//===================================================


#define	BASE_WINDING_EPSILON	0.001
#define	SPLIT_WINDING_EPSILON	0.001

/*
================
BaseWindingForNode
================
*/
winding_t	*BaseWindingForNode (node_t *node)
{
	winding_t	*w;
	node_t		*n;
	plane_t		*plane;
	vec3_t		normal;
	vec_t		dist;

	w = BaseWindingForPlane (mapplanes[node->planenum].normal
		, mapplanes[node->planenum].dist);

	// clip by all the parents
	for (n=node->parent ; n && w ; )
	{
		plane = &mapplanes[n->planenum];

		if (n->children[0] == node)
		{	// take front
			ChopWindingInPlace (&w, plane->normal, plane->dist, BASE_WINDING_EPSILON);
		}
		else
		{	// take back
			Vec3Sub(vec3_origin, plane->normal, normal);
			dist = -plane->dist;
			ChopWindingInPlace (&w, normal, dist, BASE_WINDING_EPSILON);
		}
		node = n;
		n = n->parent;
	}

	return w;
}

//============================================================

/*
==================
MakeNodePortal

create the new portal by taking the full plane winding for the cutting plane
and clipping it by all of parents of this node
==================
*/
void MakeNodePortal (node_t *node)
{
	portal_t	*new_portal, *p;
	winding_t	*w;
	vec3_t		normal;
	float		dist;
	int			side;

	w = BaseWindingForNode (node);

	// clip the portal by all the other portals in the node
	for (p = node->portals ; p && w; p = p->next[side])	
	{
		if (p->nodes[0] == node)
		{
			side = 0;
			Vec3Copy(p->plane.normal, normal);
			dist = p->plane.dist;
		}
		else if (p->nodes[1] == node)
		{
			side = 1;
			Vec3Sub(vec3_origin, p->plane.normal, normal);
			dist = -p->plane.dist;
		}
		else
		{
			side = -1;
			dist = 0;
			Error ("CutNodePortals_r: mislinked portal");
		}

		ChopWindingInPlace (&w, normal, dist, CLIP_EPSILON);
	}

	if (!w)
	{
		return;
	}

	if (WindingIsTiny (w))
	{
		c_tinyportals++;
		FreeWinding (w);
		return;
	}

	new_portal = AllocPortal ();
	new_portal->plane = mapplanes[node->planenum];
	new_portal->onnode = node;
	new_portal->winding = w;
	AddPortalToNodes (new_portal, node->children[0], node->children[1]);
}


/*
==============
SplitNodePortals

Move or split the portals that bound node so that the node's
children have portals instead of node.
==============
*/
void SplitNodePortals (node_t *node)
{
	portal_t	*p, *next_portal, *new_portal;
	node_t		*f, *b, *other_node;
	int			side;
	plane_t		*plane;
	winding_t	*frontwinding, *backwinding;

	plane = &mapplanes[node->planenum];
	f = node->children[0];
	b = node->children[1];

	for (p = node->portals ; p ; p = next_portal)	
	{
		if (p->nodes[0] == node)
			side = 0;
		else if (p->nodes[1] == node)
			side = 1;
		else
		{
			side = -1;
			Error ("SplitNodePortals: mislinked portal");
		}
		next_portal = p->next[side];

		other_node = p->nodes[!side];
		RemovePortalFromNode (p, p->nodes[0]);
		RemovePortalFromNode (p, p->nodes[1]);

//
// cut the portal into two portals, one on each side of the cut plane
//
		ClipWindingEpsilon (p->winding, plane->normal, plane->dist,
			SPLIT_WINDING_EPSILON, &frontwinding, &backwinding, qfalse);

		if (frontwinding && WindingIsTiny(frontwinding))
		{
			if (!f->tinyportals)
				Vec3Copy(frontwinding->p[0], f->referencepoint);
			f->tinyportals++;
			if (!other_node->tinyportals)
				Vec3Copy(frontwinding->p[0], other_node->referencepoint);
			other_node->tinyportals++;

			FreeWinding (frontwinding);
			frontwinding = NULL;
			c_tinyportals++;
		}

		if (backwinding && WindingIsTiny(backwinding))
		{
			if (!b->tinyportals)
				Vec3Copy(backwinding->p[0], b->referencepoint);
			b->tinyportals++;
			if (!other_node->tinyportals)
				Vec3Copy(backwinding->p[0], other_node->referencepoint);
			other_node->tinyportals++;

			FreeWinding (backwinding);
			backwinding = NULL;
			c_tinyportals++;
		}

		if (!frontwinding && !backwinding)
		{	// tiny windings on both sides
			continue;
		}

		if (!frontwinding)
		{
			FreeWinding (backwinding);
			if (side == 0)
				AddPortalToNodes (p, b, other_node);
			else
				AddPortalToNodes (p, other_node, b);
			continue;
		}
		if (!backwinding)
		{
			FreeWinding (frontwinding);
			if (side == 0)
				AddPortalToNodes (p, f, other_node);
			else
				AddPortalToNodes (p, other_node, f);
			continue;
		}
		
	// the winding is split
		new_portal = AllocPortal ();
		*new_portal = *p;
		new_portal->winding = backwinding;
		FreeWinding (p->winding);
		p->winding = frontwinding;

		if (side == 0)
		{
			AddPortalToNodes (p, f, other_node);
			AddPortalToNodes (new_portal, b, other_node);
		}
		else
		{
			AddPortalToNodes (p, other_node, f);
			AddPortalToNodes (new_portal, other_node, b);
		}
	}

	node->portals = NULL;
}


/*
================
CalcNodeBounds
================
*/
void CalcNodeBounds (node_t *node)
{
	portal_t	*p;
	int			s;
	int			i;

	// calc mins/maxs for both leafs and nodes
	ClearBounds (node->mins, node->maxs);
	for (p = node->portals ; p ; p = p->next[s])
	{
		s = (p->nodes[1] == node);
		for (i=0 ; i<p->winding->numpoints ; i++)
			AddPointToBounds (p->winding->p[i], node->mins, node->maxs);
	}
}

/*
==================
MakeTreePortals_r
==================
*/
void MakeTreePortals_r (node_t *node)
{
	int		i;

	CalcNodeBounds (node);
	if (node->mins[0] >= node->maxs[0])
	{
		_printf ("WARNING: node without a volume\n");
		_printf("node has %d tiny portals\n", node->tinyportals);
		_printf("node reference point %1.2f %1.2f %1.2f\n", node->referencepoint[0],
															node->referencepoint[1],
															node->referencepoint[2]);
	}

	for (i=0 ; i<3 ; i++)
	{
		if (node->mins[i] < MIN_WORLD_COORD || node->maxs[i] > MAX_WORLD_COORD)
		{
			_printf ("WARNING: node with unbounded volume\n");
			break;
		}
	}
	if (node->planenum == PLANENUM_LEAF)
		return;

	MakeNodePortal (node);
	SplitNodePortals (node);

	MakeTreePortals_r (node->children[0]);
	MakeTreePortals_r (node->children[1]);
}

/*
==================
MakeTreePortals
==================
*/
void MakeTreePortals (tree_t *tree)
{
	qprintf( "----- MakeTreePortals -----\n");
	MakeHeadnodePortals (tree);
	MakeTreePortals_r (tree->headnode);
	qprintf("%6d tiny portals\n", c_tinyportals);
}

/*
=========================================================

FLOOD ENTITIES

=========================================================
*/

int		c_floodedleafs;

/*
=============
FloodPortals_r
=============
*/
void FloodPortals_r (node_t *node, int dist) {
	portal_t	*p;
	int			s;

	if ( node->occupied ) {
		return;
	}

	if ( node->opaque ) {
		return;
	}

	c_floodedleafs++;
	node->occupied = dist;

	for (p=node->portals ; p ; p = p->next[s]) {
		s = (p->nodes[1] == node);
		FloodPortals_r (p->nodes[!s], dist+1);
	}
}

/*
=============
PlaceOccupant
=============
*/
qboolean PlaceOccupant (node_t *headnode, vec3_t origin, entity_t *occupant)
{
	node_t	*node;
	vec_t	d;
	plane_t	*plane;

	// find the leaf to start in
	node = headnode;
	while (node->planenum != PLANENUM_LEAF)
	{
		plane = &mapplanes[node->planenum];
		d = Vec3Dot(origin, plane->normal) - plane->dist;
		if (d >= 0)
			node = node->children[0];
		else
			node = node->children[1];
	}

	if ( node->opaque )
		return qfalse;
	node->occupant = occupant;

	FloodPortals_r (node, 1);

	return qtrue;
}

/*
=============
FloodClassnameExcluded
=============
*/
static qboolean FloodClassnameExcluded(const char *classname)
{
	static const char *excludedClassnames[] = {
		"info_vehicle_node",
		"info_vehicle_node_rotate",
		"script_model",
		"script_origin",
		"script_vehicle",
		"misc_prefab",
		"script_struct"
	};
	unsigned int i;

	for (i = 0; i < sizeof(excludedClassnames) / sizeof(excludedClassnames[0]); i++)
		if (!strcmp(classname, excludedClassnames[i]))
			return qtrue;
	return qfalse;
}

/*
=============
FloodEntities

Marks all nodes that can be reached by entites
=============
*/
qboolean FloodEntities( tree_t *tree ) {
	int		i;
	vec3_t	origin;
	const char	*cl;
	qboolean	inside;
	node_t *headnode;

	headnode = tree->headnode;
	qprintf ("--- FloodEntities ---\n");
	inside = qfalse;
	tree->outside_node.occupied = 0;

	c_floodedleafs = 0;
	for (i=1 ; i<num_entities ; i++)
	{
		GetVectorForKey (&entities[i], "origin", origin);
		if (origin[0] == vec3_origin[0] && origin[1] == vec3_origin[1] && origin[2] == vec3_origin[2])
			continue;

		cl = ValueForKey (&entities[i], "classname");
		if (FloodClassnameExcluded(cl))
			continue;

		origin[2] += 1;	// so objects on floor are ok

		if (PlaceOccupant (headnode, origin, &entities[i]))
			inside = qtrue;
	}

	qprintf("%5i flooded leafs\n", c_floodedleafs );

	if (!inside)
	{
		qprintf ("no entities in open -- no filling\n");
	}
	else if (tree->outside_node.occupied)
	{
		qprintf ("entity reached from outside -- no filling\n");
	}

	return (qboolean)(inside && !tree->outside_node.occupied);
}

/*
=========================================================

FLOOD AREAS

=========================================================
*/

int		c_areas;

/*
=============
FloodAreas_r
=============
*/
void FloodAreas_r (node_t *node)
{
	portal_t	*p;
	int			s;

	if (node->area != -1) {
		return;		// allready got it
	}
	if ( node->cluster == -1 ) {
		return;
	}

	node->area = c_areas;

	for (p=node->portals ; p ; p = p->next[s])
	{
		s = (p->nodes[1] == node);

		if ( !Portal_Passable(p) )
			continue;

		FloodAreas_r (p->nodes[!s]);
	}
}


/*
=============
FindAreas_r

Just decend the tree, and for each node that hasn't had an
area set, flood fill out from there
=============
*/
void FindAreas_r (node_t *node)
{
	if (node->planenum != PLANENUM_LEAF)
	{
		FindAreas_r (node->children[0]);
		FindAreas_r (node->children[1]);
		return;
	}

	if (node->opaque)
		return;

	if (node->area != -1)
		return;		// allready got it

	FloodAreas_r (node);
	c_areas++;
}

/*
=============
CheckAreas_r
=============
*/
void CheckAreas_r (node_t *node)
{
	if (node->planenum != PLANENUM_LEAF)
	{
		CheckAreas_r (node->children[0]);
		CheckAreas_r (node->children[1]);
		return;
	}

	if (node->opaque)
		return;

	if (node->cluster != -1)
		if (node->area == -1)
			_printf("WARNING: cluster %d has area set to -1\n", node->cluster);
}

/*
=============
FloodAreas

Mark each leaf with an area, bounded by CONTENTS_AREAPORTAL
=============
*/
void FloodAreas (tree_t *tree)
{
	qprintf ("--- FloodAreas ---\n");
	FindAreas_r( tree->headnode );

	// check for areaportal brushes that don't touch two areas
	CheckAreas_r( tree->headnode );

	qprintf ("%5i areas\n", c_areas);
}

//======================================================

int		c_outside;
int		c_inside;
int		c_solid;

/*
=============
FillOutside_r
=============
*/
void FillOutside_r (node_t *node)
{
	if (node->planenum != PLANENUM_LEAF)
	{
		FillOutside_r (node->children[0]);
		FillOutside_r (node->children[1]);
		return;
	}

	// anything not reachable by an entity
	// can be filled away
	if (!node->occupied) {
		if ( !node->opaque ) {
			c_outside++;
			node->opaque = qtrue;
		} else {
			c_solid++;
		}
	} else {
		c_inside++;
	}

}

/*
=============
FillOutside

Fill all nodes that can't be reached by entities
=============
*/
void FillOutside (node_t *headnode)
{
	c_outside = 0;
	c_inside = 0;
	c_solid = 0;
	qprintf ("--- FillOutside ---\n");
	FillOutside_r (headnode);
	qprintf ("%5i solid leafs\n", c_solid);
	qprintf ("%5i leafs filled\n", c_outside);
	qprintf ("%5i inside leafs\n", c_inside);
}


//==============================================================
typedef struct cellPortal_s {
	side_t *side;
	node_t *otherNode;
	struct cellPortal_s *next;
} cellPortal_t;
cellPortal_t *cell_portals[MAX_MAP_CELLS];
#define MAX_OCCLUDER_FACE_VERTS 256
extern int numOccluders, numOccluderPlanes, numOccluderEdges;
extern int numPortalVerts, numOccluderIndexes, numCells;
extern DiskGfxOccluder doccluders[];
extern int occluderPlanes[];
extern cod_bsp_occluder_edge_t doccluderEdges[];
extern vec3_t dportalVerts[];
extern unsigned short occluderIndexes[];
extern DiskGfxCell dcells[];
extern DiskGfxPortal dportals[];
extern int numPortals;
extern int numCullGroups, numCullGroupIndexes;
extern int cullGroupIndexes[];
unsigned char cellCullGroupBits[MAX_MAP_CELLS * MAX_MAP_CULLGROUPS / 8];	// one bit per (cell, cull group)

qboolean debugPortals = qfalse;

void PortalLeakFile( tree_t *tree, portal_t *portal );

extern void AddLeafCellPortals_r( node_t *node );
extern void EmitCellPortals( void );

/*
=============
PrintPortalWarning
=============
*/
static void PrintPortalWarning( const char *message, winding_t *w, bspbrush_t *brush ) {
	vec3_t center;
	int i;

	Vec3Clear( center );
	for ( i = 0; i < w->numpoints; i++ ) {
		Vec3Add( center, w->p[i], center );
	}
	Vec3Scale( center, 1.0f / w->numpoints, center );
	_printf( "WARNING: portal at (%.0f %.0f %.0f) map %s entity %i brush %i %s\n",
		center[0], center[1], center[2], brush->mapName, brush->entitynum, brush->brushnum, message );
}

/*
=============
SnapPortalNormal
=============
*/
static void SnapPortalNormal( vec3_t normal ) {
	int i;

	for ( i = 0; i < 3; i++ ) {
		if ( normal[i] < 0.00001f && normal[i] > -0.00001f ) {
			normal[i] = 0;
		} else if ( normal[i] > 0.99999f ) {
			normal[i] = 1;
		} else if ( normal[i] < -0.99999f ) {
			normal[i] = -1;
		}
	}
	Vec3Normalize( normal );
}

#line 905
/*
=============
AssignPortalFace
=============
*/
void AssignPortalFace( portal_t *portal, winding_t *w, bspbrush_t *realPortalBrush, side_t *realPortalFace ) {
	int			i, j;
	vec3_t		edge;
	vec4_t		normal;
	winding_t	*front, *back;
	portal_t	*newPortal;

#line 912
	assert( realPortalFace );
	assert( realPortalBrush );

#line 917
	if ( portal->manualPortalFace ) {
		if ( portal->manualPortalFace == realPortalFace ) {
			assert( portal->manualPortalBrush == realPortalBrush );

#line 933
		} else {
			PrintPortalWarning( "first overlapping portal", realPortalFace->winding, realPortalBrush );
			PrintPortalWarning( "second overlapping portal", portal->manualPortalFace->winding, portal->manualPortalBrush );
		}
		return;
	}
	assert( portal->manualPortalFace == NULL );
	assert( portal->manualPortalBrush == NULL );

#line 946
	for ( i = 0, j = w->numpoints - 1; i < w->numpoints; j = i, i++ ) {
		Vec3Sub( w->p[i], w->p[j], edge );
		if ( Vec3LengthSq( edge ) < 0.1f ) {
			continue;
		}
		Vec3Cross( portal->plane.normal, edge, normal );
		Vec3Normalize( normal );
		SnapPortalNormal( normal );
		normal[3] = Vec3Dot( normal, w->p[i] );
		ClipWindingEpsilon( portal->winding, normal, normal[3], CLIP_EPSILON, &front, &back, qfalse );
		if ( !back ) {
			assert( front );
			FreeWinding( front );
			continue;
		}
		if ( front ) {
			newPortal = AllocPortal();
			newPortal->plane = portal->plane;
			newPortal->onnode = portal->onnode;
			newPortal->winding = front;
			newPortal->manualPortalFace = NULL;
			newPortal->manualPortalBrush = NULL;
			AddPortalToNodes( newPortal, portal->nodes[0], portal->nodes[1] );
		}
		FreeWinding( portal->winding );
		portal->winding = back;
	}

	portal->manualPortalFace = realPortalFace;
	portal->manualPortalBrush = realPortalBrush;
	realPortalFace->portalIgnored = qfalse;
}

/*
=============
AssignPortalBrushSide_r
=============
*/
void AssignPortalBrushSide_r( side_t *side, bspbrush_t *brush, const vec4_t *sidePlanes, node_t *node, tree_t *tree ) {
	portal_t	*p;
	plane_t		*plane;
	winding_t	*w;
	int			s, i, j;

	if ( node->planenum != PLANENUM_LEAF ) {
		plane = &mapplanes[node->planenum];
		s = WindingOnPlaneSide( side->winding, plane->normal, plane->dist );
		if ( s != SIDE_BACK ) {
			AssignPortalBrushSide_r( side, brush, sidePlanes, node->children[0], tree );
		}
		if ( s != SIDE_FRONT ) {
			AssignPortalBrushSide_r( side, brush, sidePlanes, node->children[1], tree );
		}
		return;
	}

	if ( node->opaque ) {
		return;
	}
	plane = &mapplanes[side->planenum];
	for ( p = node->portals; p; p = p->next[s] ) {
		s = ( p->nodes[1] == node );
		if ( p->nodes[0]->opaque || p->nodes[1]->opaque ) {
			continue;
		}
		if ( WindingOnPlaneSide( p->winding, plane->normal, plane->dist ) != SIDE_ON ) {
			continue;
		}
		w = CopyWinding( p->winding );
		for ( i = 0; i < side->visibleHull->numpoints; i++ ) {
			if ( !w ) {
				break;
			}
			ChopWindingInPlace( &w, (float *)sidePlanes[i], sidePlanes[i][3], CLIP_EPSILON );
		}
		if ( !w ) {
			continue;
		}
		for ( j = 0; j < w->numpoints; j++ ) {
			SnapPointToPlanes( sidePlanes, side->visibleHull->numpoints, w->p[j], 1.0f, CLIP_EPSILON );
		}
		AssignPortalFace( p, w, brush, side );
		FreeWinding( w );
	}
}

#line 1048
/*
=============
AssignPortalBrushSides
=============
*/
static void AssignPortalBrushSides( bspbrush_t *brushList, tree_t *tree ) {
	bspbrush_t	*brush;
	side_t		*side;
	winding_t	*w;
	vec4_t		sidePlanes[MAX_POINTS_ON_WINDING];
	vec3_t		edge;
	int			i, j, k;

	for ( brush = brushList; brush; brush = brush->next ) {
		for ( i = 0; i < brush->sideCount; i++ ) {
			side = &brush->sides[i];
			if ( !( side->surfaceFlags & SURF_PORTAL ) ) {
				continue;
			}
			w = side->visibleHull;
			if ( !w ) {
				continue;
			}
			for ( j = 0; j < w->numpoints; j++ ) {
				Vec3Sub( w->p[(j + 1) % w->numpoints], w->p[j], edge );
				Vec3Cross( edge, mapplanes[side->planenum].normal, sidePlanes[j] );
				Vec3Normalize( sidePlanes[j] );
				sidePlanes[j][3] = Vec3Dot( sidePlanes[j], w->p[j] );
				for ( k = 0; k < w->numpoints; k++ ) {
					assert( Vec3Dot( sidePlanes[j], w->p[k] ) - sidePlanes[j][3] > min( -EQUAL_EPSILON, -0.000001f * fabs( sidePlanes[j][3] ) ) );
				}
			}
			side->portalIgnored = qtrue;
			AssignPortalBrushSide_r( side, brush, sidePlanes, tree->headnode, tree );
			if ( side->portalIgnored ) {
				PrintPortalWarning( "is not at a BSP split, is floating, or is next to a solid brush", side->visibleHull, brush );
			}
			side->portalCellCount[0] = 0;
			side->portalCellCount[1] = 0;
			side->portalBrush = brush;
		}
	}
}

#line 1095
/*
=============
InitNodeCells_r
=============
*/
void InitNodeCells_r( node_t *node ) {
	node->cellnum = node->opaque ? CELLNUM_SOLID : CELLNUM_UNKNOWN;
	node->occupied = 0x7fffffff;
	if ( node->planenum != PLANENUM_LEAF ) {
		assert( node->children[0]->parent == node );
		assert( node->children[1]->parent == node );
		InitNodeCells_r( node->children[0] );
		InitNodeCells_r( node->children[1] );
	}
}

/*
=============
FloodOutsideCells_r
=============
*/
void FloodOutsideCells_r( node_t *node ) {
	portal_t *p;
	int s;

	if (node->cellnum == -1 || node->opaque)
		return;
	node->opaque = qtrue;
	node->cellnum = -1;
	for (p = node->portals; p; p = p->next[s]) {
		s = (p->nodes[1] == node);
		if (!p->manualPortalFace)
			FloodOutsideCells_r(p->nodes[!s]);
	}
}

#line 1140
/*
=============
FloodCell_r
=============
*/
void FloodCell_r( node_t *node, int dist, tree_t *tree ) {
	portal_t *p;
	int s, i;

	if ( node->cellnum == numCells || node->opaque ) {
		return;
	}
	assert( node->cellnum == CELLNUM_UNKNOWN );
	node->cellnum = numCells;
	for ( i = 0; i < 3; i++ ) {
		if ( dcells[node->cellnum].mins[i] > node->mins[i] ) {
			dcells[node->cellnum].mins[i] = node->mins[i];
		}
		if ( dcells[node->cellnum].maxs[i] < node->maxs[i] ) {
			dcells[node->cellnum].maxs[i] = node->maxs[i];
		}
	}
	for ( p = node->portals; p; p = p->next[s] ) {
		s = ( p->nodes[1] == node );
		if ( WindingIsTiny( p->winding ) ) {
			continue;
		}
		if ( !p->manualPortalFace ) {
			FloodCell_r( p->nodes[!s], dist + 1, tree );
		} else if ( p->nodes[!s]->cellnum == node->cellnum ) {
			PortalLeakFile( tree, p );
		}
	}
}

/*
=============
AssignBspCells
=============
*/
void AssignBspCells( node_t *node, tree_t *tree ) {
	if ( node->planenum != PLANENUM_LEAF ) {
		AssignBspCells( node->children[0], tree );
		AssignBspCells( node->children[1], tree );
		return;
	}
	if ( node->cellnum != CELLNUM_UNKNOWN || node->opaque ) {
		return;
	}
	ClearBounds( dcells[numCells].mins, dcells[numCells].maxs );
	FloodCell_r( node, 1, tree );
	numCells++;
}

#line 1205
/*
=============
IgnoreSameCellPortals_r
=============
*/
void IgnoreSameCellPortals_r( node_t *node ) {
	portal_t *p;
	int s;

	if ( node->planenum != PLANENUM_LEAF ) {
		IgnoreSameCellPortals_r( node->children[0] );
		IgnoreSameCellPortals_r( node->children[1] );
		return;
	}
	if ( node->opaque ) {
		return;
	}
	assert( node->cellnum != CELLNUM_UNKNOWN );
	for ( p = node->portals; p; p = p->next[s] ) {
		s = ( p->nodes[1] == node );
		if ( p->manualPortalFace && p->nodes[0]->cellnum == p->nodes[1]->cellnum && !p->manualPortalFace->portalIgnored ) {
			p->manualPortalFace->portalIgnored = qtrue;
			PrintPortalWarning( "has the same cell on both sides, portal ignored", p->manualPortalFace->visibleHull, p->manualPortalBrush );
		}
	}
}

#line 1242
/*
=============
AddLeafCellPortals_r
=============
*/
void AddLeafCellPortals_r( node_t *node ) {
	portal_t *p;
	cellPortal_t *cp;
	DiskGfxCell *cell;
	int s;

	if ( node->planenum != PLANENUM_LEAF ) {
		AddLeafCellPortals_r( node->children[0] );
		AddLeafCellPortals_r( node->children[1] );
		return;
	}
	if ( node->opaque ) {
		return;
	}
	assert( node->cellnum >= 0 );
	cell = &dcells[node->cellnum];
	for ( p = node->portals; p; p = p->next[s] ) {
		s = ( p->nodes[1] == node );
		if ( !p->manualPortalFace || p->manualPortalFace->portalIgnored ) {
			continue;
		}
		for ( cp = cell_portals[node->cellnum]; cp; cp = cp->next ) {
			if ( cp->side == p->manualPortalFace ) {
				break;
			}
		}
		if ( cp ) {
			continue;
		}
		cp = malloc( sizeof( *cp ) );
		cp->side = p->manualPortalFace;
		cp->otherNode = p->nodes[!s];
		cp->next = cell_portals[node->cellnum];
		cell_portals[node->cellnum] = cp;
		cell->portalCount++;
	}
}

/*
=============
AddOccluderEdge
=============
*/
#line 1297
static void AddOccluderEdge( DiskGfxOccluder *occluder, byte v0, byte v1 ) {
	byte	planeIndex;
	int		i;

	planeIndex = numOccluderPlanes - occluder->firstPlane - 1;
	assertWithInt( planeIndex == numOccluderPlanes - occluder->firstPlane - 1, numOccluderPlanes - occluder->firstPlane - 1 );

	for ( i = occluder->firstEdge; i < numOccluderEdges; i++ )
	{
		if ( doccluderEdges[i].vertex[0] == v1 && doccluderEdges[i].vertex[1] == v0 )
		{
			assert( doccluderEdges[i].planeIndex[1] == doccluderEdges[i].planeIndex[0] );
			doccluderEdges[i].planeIndex[1] = planeIndex;
			assert( doccluderEdges[i].planeIndex[1] != doccluderEdges[i].planeIndex[0] );
			return;
		}
	}
	doccluderEdges[numOccluderEdges].vertex[0] = v0;
	doccluderEdges[numOccluderEdges].vertex[1] = v1;
	doccluderEdges[numOccluderEdges].planeIndex[0] = planeIndex;
	doccluderEdges[numOccluderEdges].planeIndex[1] = planeIndex;
	numOccluderEdges++;
}

/*
=============
EmitOccluders
=============
*/
#line 1334
void EmitOccluders( entity_t *entity ) {
	bspbrush_t *brush;
	DiskGfxOccluder *occluder;
	side_t *side;
	vec3_t maxs[MAX_MAP_OCCLUDERS], mins[MAX_MAP_OCCLUDERS];
	byte vertices[MAX_OCCLUDER_FACE_VERTS];
	int i, j, k, vertex;
	cplane_t plane;

	assert( entity_num == 0 );
	assert( numOccluders == 0 );
	assert( numOccluderIndexes == 0 );

	for ( brush = entity->brushes; brush; brush = brush->next ) {
		if ( !brush->isOccluder ) {
			continue;
		}
		if ( brush->sideCount > MAX_OCCLUDER_FACE_VERTS ) {
			Error( "more than 256 faces on occluder map %s entity %i brush %in", brush->mapName, brush->entitynum, brush->brushnum );
		}
		if ( numOccluders == MAX_MAP_OCCLUDERS ) {
			Error( "MAX_MAP_OCCLUDERS" );
		}
		occluder = &doccluders[numOccluders];
		ClearBounds( mins[numOccluders], maxs[numOccluders] );
		occluder->firstPlane = numOccluderPlanes;
		occluder->firstEdge = numOccluderEdges;
		occluder->firstPortalVertex = numPortalVerts;
		for ( i = 0; i < brush->sideCount; i++ ) {
			side = &brush->sides[i];
			if ( side->bevel ) {
				continue;
			}
			if ( !side->winding ) {
				continue;
			}
			occluderPlanes[numOccluderPlanes++] = side->planenum;
			mapplanes[side->planenum].used = qtrue;
			if ( side->winding->numpoints > MAX_OCCLUDER_FACE_VERTS ) {
				Error( "more than 256 vertices on a face of occluder map %s entity %i brush %in", brush->mapName, brush->entitynum, brush->brushnum );
			}
			for ( j = 0; j < side->winding->numpoints; j++ ) {
				for ( vertex = occluder->firstPortalVertex; vertex < numPortalVerts; vertex++ ) {
					if ( Vec3CompareEpsilon( dportalVerts[vertex], side->winding->p[j] ) ) {
						goto vertexFound;
					}
				}
				if ( numPortalVerts - occluder->firstPortalVertex > MAX_OCCLUDER_FACE_VERTS - 1 ) {
					Error( "more than 256 unique vertices in occluder map %s entity %i brush %i\n", brush->mapName, brush->brushnum, brush->entitynum );
				}
				Vec3Copy( side->winding->p[j], dportalVerts[numPortalVerts] );
				AddPointToBounds( dportalVerts[numPortalVerts], mins[numOccluders], maxs[numOccluders] );
				numPortalVerts++;
vertexFound:
				vertices[j] = vertex;
				if ( j > 0 ) {
					AddOccluderEdge( occluder, vertices[j-1], vertices[j] );
				}
			}
			AddOccluderEdge( occluder, vertices[side->winding->numpoints-1], vertices[0] );
		}
		occluder->planeCount = numOccluderPlanes - occluder->firstPlane;
		occluder->edgeCount = numOccluderEdges - occluder->firstEdge;
		occluder->portalVertexCount = numPortalVerts - occluder->firstPortalVertex;
		numOccluders++;
		for ( i = occluder->firstEdge; i < numOccluderEdges; i++ ) {
			if ( doccluderEdges[i].planeIndex[0] == doccluderEdges[i].planeIndex[1] ) {
				Error( "unmatched edge in occluder map %s entity %i brush %i\n", brush->mapName, brush->entitynum, brush->brushnum );
			}
		}
	}
	for ( i = 0; i < numCells; i++ ) {
		dcells[i].firstOccluder = numOccluderIndexes;
		for ( j = 0; j < numOccluders; j++ ) {
			if ( mins[j][0] >= dcells[i].maxs[0] || maxs[j][0] <= dcells[i].mins[0]
				|| mins[j][1] >= dcells[i].maxs[1] || maxs[j][1] <= dcells[i].mins[1]
				|| mins[j][2] >= dcells[i].maxs[2] || maxs[j][2] <= dcells[i].mins[2] ) {
				continue;
			}
			for ( k = doccluders[j].firstPlane; k < numOccluderPlanes; k++ ) {
				Vec3Copy( mapplanes[occluderPlanes[k]].normal, plane.normal );
				plane.dist = mapplanes[occluderPlanes[k]].dist;
				SetPlaneSignbits( &plane );
				if ( BoxOnPlaneSide( dcells[i].mins, dcells[i].maxs, &plane ) == 1 ) {
					goto nextOccluder;
				}
			}
			if ( numOccluderIndexes == MAX_MAP_OCCLUDER_INDEXES ) {
				Error( "MAX_MAP_OCCLUDER_INDEXES" );
			}
			occluderIndexes[numOccluderIndexes++] = j;
nextOccluder:
			;
		}
		dcells[i].occluderCount = numOccluderIndexes - dcells[i].firstOccluder;
		if ( !dcells[i].occluderCount ) {
			dcells[i].firstOccluder = 0;
		}
	}
}

/*
=============
LeafBoundaryPlaneOrientation
=============
*/
int LeafBoundaryPlaneOrientation( int planenum, node_t *leaf, float epsilon ) {
	portal_t *p;
	int s, i;
	float d;
	plane_t *plane;

	plane = &mapplanes[planenum];
	for (p = leaf->portals; p; p = p->next[s]) {
		s = (p->nodes[1] == leaf);
		for (i = 0; i < p->winding->numpoints; i++) {
			d = Vec3Dot( p->winding->p[i], plane->normal ) - plane->dist;
			if (d < -epsilon)
				return planenum;
			if (d > epsilon)
				return planenum ^ 1;
		}
	}
	return -1;
}

/*
=============
CellPortalPlaneForLeaf
=============
*/
static int CellPortalPlaneForLeaf( side_t *side, node_t *leaf ) {
	float epsilon;
	vec3_t center;
	int planenum, result;

	planenum = side->planenum;
	epsilon = 0.125f;
	do {
		result = LeafBoundaryPlaneOrientation(planenum, leaf, epsilon);
		if (result != -1)
			return result;
		epsilon *= 0.5f;
	} while (epsilon > 0.0005f);
	WindingCenter(side->winding, center);
	Error("couldn't determine plane for portal; shouldn't happen unless there is a bsp leaf with no volume\nportal center = (%g %g %g)\n", center[0], center[1], center[2]);
	return -1;
}

/*
=============
EmitCellPortals
=============
*/
void EmitCellPortals( void ) {
	int i, j, portalnum, planenum, orientation, badPortals, bit;
	cellPortal_t *cp;
	winding_t *w;

	numPortals = 0;
	numCullGroupIndexes = 0;
	badPortals = 0;
	for (i = 0; i < numCells; i++) {
		dcells[i].firstPortal = numPortals;
		for (cp = cell_portals[i]; cp; cp = cp->next) {
			w = cp->side->visibleHull;
			RemoveColinearPoints(w);
			portalnum = numPortals++;
			planenum = CellPortalPlaneForLeaf(cp->side, cp->otherNode) ^ 1;
			dportals[portalnum].planeIndex = planenum;
			dportals[portalnum].cellIndex = cp->otherNode->cellnum;
			dportals[portalnum].firstPortalVertex = numPortalVerts;
			dportals[portalnum].portalVertexCount = w->numpoints;
			mapplanes[planenum].used = qtrue;
			if (planenum == cp->side->planenum) {
				for (j = 0; j < w->numpoints; j++) {
					Vec3Copy(w->p[j], dportalVerts[numPortalVerts]);
					numPortalVerts++;
				}
				orientation = 0;
			} else {
				for (j = w->numpoints - 1; j >= 0; j--) {
					Vec3Copy(w->p[j], dportalVerts[numPortalVerts]);
					numPortalVerts++;
				}
				orientation = 1;
			}
			if (cp->side->portalCellCount[orientation] == 1
				&& cp->side->portalCellCount[orientation ^ 1] <= 1) {
				PrintPortalWarning( "sees into two cells (aka portal t-junction)", cp->side->winding, cp->side->portalBrush );
				badPortals++;
			}
			cp->side->portalCellCount[orientation]++;
		}
		dcells[i].firstCullGroup = numCullGroupIndexes;
		dcells[i].cullGroupCount = 0;
		for (j = 0; j < numCullGroups; j++) {
			bit = (i << 11) + j;
			if (cellCullGroupBits[bit >> 3] & (1 << (bit & 7))) {
				cullGroupIndexes[numCullGroupIndexes++] = j;
				dcells[i].cullGroupCount++;
			}
		}
	}
	if (badPortals)
		Error("aborting due to %i bad portals", badPortals);
}

/* Clear boundary lists, collect them from the tree, then emit both ranges. */
/*
=============
EmitCellPortalsAndOccluders
=============
*/
void EmitCellPortalsAndOccluders( entity_t *entity, node_t *headnode ) {
	memset( cell_portals, 0, sizeof( cell_portals ) );
	AddLeafCellPortals_r( headnode );
	EmitOccluders( entity );
	EmitCellPortals();
}

/* Dead-code reconstruction (not original source): the retail portals .bss keeps three unreferenced zero bytes
   here (0x0151BC1E..0x0151BC20, between the assert flags of EmitOccluders and RemapPortalPlanes); no retail
   instruction uses them, names unknown; see notes/LEAD_STORAGE_20261203.md */
char portalUnusedA = 0;
char portalUnusedB = 0;
char portalUnusedC = 0;

#line 1623
/*
=============
RemapPortalPlanes
=============
*/
void RemapPortalPlanes( const int *planeMap ) {
	int i;

	assert( planeMap );

	for ( i = 0; i < numPortals; i++ ) {
		assert( dportals[i].planeIndex >= 0 && dportals[i].planeIndex < nummapplanes );
		assert( planeMap[dportals[i].planeIndex] >= 0 && planeMap[dportals[i].planeIndex] < numplanes );
		dportals[i].planeIndex = planeMap[dportals[i].planeIndex];
	}
}

#line 1642
/*
=============
RemapOccluderPlanes
=============
*/
void RemapOccluderPlanes( const int *planeMap ) {
	int i;

	assert( planeMap );

	for ( i = 0; i < numOccluderPlanes; i++ ) {
		assert( occluderPlanes[i] >= 0 && occluderPlanes[i] < nummapplanes );
		assert( planeMap[occluderPlanes[i]] >= 0 && planeMap[occluderPlanes[i]] < numplanes );
		occluderPlanes[i] = planeMap[occluderPlanes[i]];
	}
}

/*
=============
PropagateNodeCells_r
=============
*/
int PropagateNodeCells_r( node_t *node ) {
	int cell;
	if (node->planenum != PLANENUM_LEAF) {
		cell = PropagateNodeCells_r(node->children[0]);
		if (cell == PropagateNodeCells_r(node->children[1])) {
			node->cellnum = cell;
		} else {
			node->cellnum = -2;
		}
	}
	return node->cellnum;
}

/*
=============
PortalizeNode
=============
*/
static void PortalizeNode( tree_t *tree, int skipBuild ) {
	numCells = 0;
	InitNodeCells_r( tree->headnode );
	if ( !skipBuild ) {
		tree->outside_node.cellnum = CELLNUM_UNKNOWN;
		FloodOutsideCells_r( &tree->outside_node );
	}
	AssignBspCells( tree->headnode, tree );
	IgnoreSameCellPortals_r( tree->headnode );
	PropagateNodeCells_r( tree->headnode );
	if ( !numCells ) {
		Error( "no cells in map; map is probably empty or has no structural brushes\n" );
	}
	qprintf( "%5i unique cells\n", numCells );
}

/*
=============
WriteDebugPortalFace
=============
*/
static void WriteDebugPortalFace( vec3_t points[3], FILE *f, const char *material ) {
	int i;

	for ( i = 0; i < 3; i++ ) {
		fprintf( f, "( %g %g %g ) ", points[i][0], points[i][1], points[i][2] );
	}
	fprintf( f, "%s %i %i 0 0.25 0.25 0 0\n", material, rand() & 63, rand() & 63 );
}

/*
=============
WriteDebugPortalBrush
=============
*/
static void WriteDebugPortalBrush( winding_t *w, const vec3_t normal, FILE *f, const char *material ) {
	vec3_t	points[3];
	vec3_t	offset;
	int		i;

	Vec3Copy( normal, offset );
	fprintf( f, "{\n" );
	Vec3Copy( w->p[2], points[0] );
	Vec3Copy( w->p[1], points[1] );
	Vec3Copy( w->p[0], points[2] );
	WriteDebugPortalFace( points, f, material );
	for ( i = 0; i < w->numpoints; i++ ) {
		Vec3Copy( w->p[i], points[0] );
		Vec3Copy( w->p[( i + 1 ) % w->numpoints], points[1] );
		Vec3Add( offset, w->p[i], points[2] );
		WriteDebugPortalFace( points, f, "portal_nodraw" );
	}
	Vec3Add( offset, w->p[0], points[0] );
	Vec3Add( offset, w->p[1], points[1] );
	Vec3Add( offset, w->p[2], points[2] );
	WriteDebugPortalFace( points, f, "portal_nodraw" );
	fprintf( f, "}\n" );
}

/*
=============
WritePortalDebugMap_r
=============
*/
void WritePortalDebugMap_r( node_t *node, FILE *f ) {
	portal_t	*p;
	int			s;
	const char	*material;

	if ( node->planenum != PLANENUM_LEAF ) {
		WritePortalDebugMap_r( node->children[0], f );
		WritePortalDebugMap_r( node->children[1], f );
		return;
	}
	for ( p = node->portals; p; p = p->next[s] ) {
		s = ( p->nodes[1] == node );
		if ( s ) {
			continue;
		}
		if ( p->manualPortalFace ) {
			material = "portal";
		} else if ( p->nodes[0]->opaque || p->nodes[1]->opaque ) {
			material = "portal_debug_solid";
		} else {
			material = "portal_debug_trans";
		}
		WriteDebugPortalBrush( p->winding, p->plane.normal, f, material );
	}
}

#line 1774
/*
=============
WritePortalDebugMap
=============
*/
static void WritePortalDebugMap( tree_t *tree ) {
	char		filename[1024];
	FILE		*f;

	assert( tree );

	sprintf( filename, "%s_portals.map", source );
	f = fopen( filename, "w" );
	if ( !f ) {
		return;
	}
	fprintf( f, "iwmap %i\n{\n\"classname\" \"worldspawn\"\n", 4 );
	WritePortalDebugMap_r( tree->headnode, f );
	fprintf( f, "}\n" );
	fclose( f );
}

/*
=============
BuildPortalsAndCells
=============
*/
void BuildPortalsAndCells( bspbrush_t *brushList, tree_t *tree, int skipBuild ) {
	qprintf( "----- Building Portals and Cells -----\n" );
	AssignPortalBrushSides( brushList, tree );
	PortalizeNode( tree, skipBuild );
	if ( debugPortals ) {
		WritePortalDebugMap( tree );
	}
}
