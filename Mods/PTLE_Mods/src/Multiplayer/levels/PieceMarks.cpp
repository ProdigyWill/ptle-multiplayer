#include "PieceMarks.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERModel.h"

#include <Windows.h>


static SRWLOCK g_marksLock = SRWLOCK_INIT;
static std::vector<PieceMark> g_marks;

static Vector3f Rotated( const float q[4], const Vector3f& v )
{
	// v + 2w (q x v) + 2 q x (q x v)
	const float cx = q[1] * v.z - q[2] * v.y, cy = q[2] * v.x - q[0] * v.z, cz = q[0] * v.y - q[1] * v.x;
	Vector3f out;
	out.x = v.x + 2.0F * (q[3] * cx + q[1] * cz - q[2] * cy);
	out.y = v.y + 2.0F * (q[3] * cy + q[2] * cx - q[0] * cz);
	out.z = v.z + 2.0F * (q[3] * cz + q[0] * cy - q[1] * cx);
	return out;
}

PieceMark MarkOf( const EIStaticModel* piece, const float position[3], const float rotation[4], float away )
{
	PieceMark mark;
	mark.away = away;
	const AABB& box = piece->m_modelResource ? piece->m_modelResource->m_bounds : piece->m_bounds;
	for ( int i = 0; i < 8; i++ ) {
		Vector3f corner;
		corner.x = (i & 1) ? box.m_max.x : box.m_min.x;
		corner.y = (i & 2) ? box.m_max.y : box.m_min.y;
		corner.z = (i & 4) ? box.m_max.z : box.m_min.z;
		if ( piece->m_modelResource ) {
			corner = Rotated( rotation, corner );
			corner.x += position[0];
			corner.y += position[1];
			corner.z += position[2];
		}
		mark.corners[i] = corner;
	}
	return mark;
}

void ShowMarks( const std::vector<PieceMark>& marks )
{
	AcquireSRWLockExclusive( &g_marksLock );
	g_marks = marks;
	ReleaseSRWLockExclusive( &g_marksLock );
}

std::vector<PieceMark> MarksShown()
{
	AcquireSRWLockShared( &g_marksLock );
	const std::vector<PieceMark> marks = g_marks;
	ReleaseSRWLockShared( &g_marksLock );
	return marks;
}
