// aabbtree.h -- generic AABB tree builder (cod2map aabbtree.cpp)
// Structure layouts from the target; names follow the CoD5 cod2rad descendant (GenericAabbTree) where the CoD2
// asserts do not name them (tree->itemCount, tree->firstChild == aabbTreeCount).

#ifndef __AABBTREE_H__
#define __AABBTREE_H__

struct GenericAabbTree
{
	int		firstItem;
	int		itemCount;
	int		firstChild;
	int		childCount;
};

struct GenericAabbTreeOptions
{
	void	*items;
	int		itemCount;
	int		itemSize;
	int		reorderBounds;
	float	( *mins )[3];
	float	( *maxs )[3];
	GenericAabbTree	*nodes;
	int		maxNodes;
	int		minItemsPerLeaf;
	int		maxLeafItems;
};

int BuildAabbTree( const GenericAabbTreeOptions *options );

#endif
