// Animation matrix and quaternion conversion helpers.

#ifndef __XANIM_PUBLIC_H__
#define __XANIM_PUBLIC_H__

typedef struct DObjAnimMat_s
{
	float quat[4];
	float trans[3];
	float transWeight;
} DObjAnimMat;

#define assertVec3NotNaN( v ) assert( !IS_NAN((v)[0]) && !IS_NAN((v)[1]) && !IS_NAN((v)[2]) )

#pragma optimize( "p", off )
#line 306
__inline void LocalConvertQuatToMat( const DObjAnimMat *mat, vec3_t axis[3] )
{
	vec3_t scaledQuat;
	float xx, xy, xz, xw;
	float yy, yz, yw;
	float zz, zw;

	Vec3Scale( mat->quat, mat->transWeight, scaledQuat );
	xx = scaledQuat[0] * mat->quat[0];
	xy = scaledQuat[0] * mat->quat[1];
	xz = scaledQuat[0] * mat->quat[2];
	xw = scaledQuat[0] * mat->quat[3];
	yy = scaledQuat[1] * mat->quat[1];
	yz = scaledQuat[1] * mat->quat[2];
	yw = scaledQuat[1] * mat->quat[3];
	zz = scaledQuat[2] * mat->quat[2];
	zw = scaledQuat[2] * mat->quat[3];
	axis[0][0] = 1.0f - (yy + zz);
	axis[0][1] = xy + zw;
	axis[0][2] = xz - yw;
	axis[1][0] = xy - zw;
	axis[1][1] = 1.0f - (xx + zz);
	axis[1][2] = yz + xw;
	axis[2][0] = xz + yw;
	axis[2][1] = yz - xw;
	axis[2][2] = 1.0f - (xx + yy);
	assertVec3NotNaN( axis[0] );
	assertVec3NotNaN( axis[1] );
	assertVec3NotNaN( axis[2] );
}


#pragma optimize( "p", on )
#endif
