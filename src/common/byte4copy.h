#ifndef BYTE4COPY_H
#define BYTE4COPY_H

inline void Byte4Copy( const unsigned char from[4], unsigned char to[4] )
{
	*(int *)to = *(const int *)from;
}

#endif
