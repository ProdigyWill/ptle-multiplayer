#pragma once

#include "ptle/math/Vector3f.h"

#include <vector>


class EIStaticModel;


// Where pieces that vanished (crumble, blink) will be again : the edges of their box, drawn with
// the flags (FlagDraw.h). They light up from the corners as the time goes by, and meet when the
// piece is back.

struct PieceMark
{
	Vector3f corners[8];   // Bit 0 : its box's high x, bit 1 : its y, bit 2 : its z.
	float    away;         // How much of its time away has passed, 0 to 1.
};

PieceMark MarkOf( const EIStaticModel* piece, const float position[3], const float rotation[4], float away );

	/// The marks to draw from now on (the game's thread; none : an empty list).
void ShowMarks( const std::vector<PieceMark>& marks );

	/// A copy of them (the drawing thread).
std::vector<PieceMark> MarksShown();
