// Shared inline range test for triangle auxiliary data.
#ifndef TRIS_AUXDATA_H
#define TRIS_AUXDATA_H

inline bool AuxDataOverlaps( int auxElemSize, const void *from, int fromIndex, const void *to, int toIndex, int copyCount )
{
	const byte	*fromData;
	const byte	*toData;
	int			byteCount;

	fromData = (const byte *)from + fromIndex * auxElemSize;
	toData = (const byte *)to + toIndex * auxElemSize;
	byteCount = copyCount * auxElemSize;
	if ( fromData + byteCount <= toData )
		return false;
	if ( toData + byteCount <= fromData )
		return false;
	return true;
}


#endif
