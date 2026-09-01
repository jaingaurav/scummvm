/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef STARTREK_SPACE_H
#define STARTREK_SPACE_H

#include "fixedint.h"

namespace StarTrek {

template<typename T>
struct TPoint {
	T x;
	T y;
	T z;

	TPoint() : x(0), y(0), z(0) {}
	TPoint(T _x, T _y, T _z) : x(_x), y(_y), z(_z) {}

	int32 getDiagonal() {
		return (int32)sqrt((double)x * x + y * y + z * z);
	}

	TPoint<T> operator+(const TPoint<T> &p) const {
		TPoint<T> p2;
		p2.x = x + p.x;
		p2.y = y + p.y;
		p2.z = z + p.z;
		return p2;
	}
	TPoint<T> operator-(const TPoint<T> &p) const {
		TPoint<T> p2;
		p2.x = x - p.x;
		p2.y = y - p.y;
		p2.z = z - p.z;
		return p2;
	}
	void operator+=(const TPoint &p) {
		x += p.x;
		y += p.y;
		z += p.z;
	}
	void operator-=(const TPoint &p) {
		x -= p.x;
		y -= p.y;
		z -= p.z;
	}
	T &operator[](int i) {
		if (i == 0)
			return x;
		else if (i == 1)
			return y;
		else if (i == 2)
			return z;

		// Unknown Out of Range
		assert(false);
		return x;
	}
	T operator[](int i) const {
		if (i == 0)
			return x;
		else if (i == 1)
			return y;
		else if (i == 2)
			return z;

		// Unknown Out of Range
		assert(false);
		return x;
	}
};

typedef TPoint<int32> Point3;
typedef TPoint<int16> Point3_Short;
typedef TPoint<Fixed14> Point_Fixed14;


template<typename T>
struct TMatrix {
private:
	T m[3];

public:
	TMatrix() {
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++)
				m[i][j] = 0;
	}
	T &operator[](int i) {
		return m[i];
	};
	T operator[](int i) const {
		return m[i];
	};

	TMatrix operator*(const TMatrix &m2) const {
		TMatrix ret;
		for (int i = 0; i < 3; i++) {
			for (int j = 0; j < 3; j++) {
				ret[i][j] = 0;
				for (int a = 0; a < 3; a++)
					ret[i][j] += m[i][a] * m2[a][j];
			}
		}
		return ret;
	}

	void operator*=(const TMatrix &m2) {
		*this = *this * m2;
	}

	TMatrix<T> invert() const {
		TMatrix<T> ret;
		for (int i = 0; i < 3; i++) {
			for (int j = 0; j < 3; j++) {
				ret[i][j] = m[j][i];
			}
		}
		return ret;
	}
};

typedef TMatrix<Point_Fixed14> Matrix;

struct Star {
	bool active;
	Point3 pos;
};

// What an object is, and so how it is drawn. A free slot is left at none.
enum R3ObjectType {
	kR3ObjectNone = 0,
	kR3ObjectPlanet = 1,		// surface generated per frame
	kR3ObjectShip = 2,		// one of the pre-rendered views
	kR3ObjectBillboard = 3,		// a flat shape, its owner may supply the bitmap
	kR3ObjectExplosion = 4
};

// An object in space. R3 is the DOS build's own word for these, not a name the port
// invented: its errors read "AddR3: out of shapes." (1972:03b2), "DelR3: shape not
// found." (1972:03fc) and "Shape width too big in DrawR3Shape!" (1972:23a2), and the
// pre-rendered views take the r3s suffix the loader picks up at 2b1e:086f. What the
// name stands for is not recoverable from the binary.
struct R3 {
	Point3 pos; // 0x0
	Matrix matrix; // 0xc
	int16 objectType; // 0x1e: an R3ObjectType
	int16 shapeId; // 0x20: index of the art set this object draws with
	int16 boundRadius; // 0x22: the object's own width in world units
	int16 scale; // 0x24: numerator of the apparent size at that distance
	Point3_Short speed; // 0x26
	int32 funcPtr1; // 0x2c
	int32 funcPtr2; // 0x30
	int16 field34; // 0x34
	Point3 viewPos; // 0x36: the position turned into the camera's frame
	Matrix matrix2; // 0x42
	int32 viewDistance; // 0x54: how far off the object is, and the draw order
	int16 screenX; // 0x58: where viewPos lands on the screen
	int16 screenY; // 0x5a
	Bitmap *bitmap; // 0x68 (was: shpFile)
	// 0x6a (was: bitmapOffset)
	double field80; // 0x80
	double field88; // 0x88
	double field90; // 0x90
	double field98; // 0x98
	Matrix viewMatrix;   // 0x6c: orientation the current view was rendered from
	bool mirrored = false; // 0x7e: this view is drawn horizontally mirrored
	int16 planetSeed = 0;    // 0xb0: seed for this planet's generated surface
	int16 planetClass = 0;   // 0xb2: which row of planetSurfaceColors to draw with
	int16 planetRadius = 0;  // 0xa0
};

// Angles are measured in units of 0x400 to the full turn, and ratios are Fixed14.
// The tables built at 2407:0004 are sized to match: 0x101 cosines, 0x81 tangents.
#define FULL_TURN 0x400
#define HALF_TURN (FULL_TURN / 2)
#define QUARTER_TURN (FULL_TURN / 4)
#define EIGHTH_TURN (FULL_TURN / 8)

// An angle in those units as radians, for the trig the port does in floating point.
double r3Radians(int32 units);

// How much of the sky a starfield covers, as a half angle: a half turn over the
// magnification at DS:0x66, divided at each call site (11dc:08f0 for the bridge
// viewscreen, 11dc:0877 for the full screen one). DS:0x66 is a variable and not a
// constant: it starts at 6, 11dc:26fd puts 4 in it when the tactical view takes the
// whole screen and 11dc:2727 puts 6 back when it gives it up, and the '.' and ','
// keys move it between 4 and 8 (11dc:1a36, 11dc:1a09) and rebuild the current
// viewport (11dc:1a68). These two are those defaults, 30 and 45 degrees; the
// magnification keys are still a TODO in the bridge key handler.
#define BRIDGE_VIEW_HALF_ANGLE (HALF_TURN / 6)
#define FULL_SCREEN_VIEW_HALF_ANGLE (HALF_TURN / 4)

// Maximum number of stars visible at once in the starfields
#define NUM_STARS 16

// Maximum number of R3 objects in space at once
#define NUM_SPACE_OBJECTS 0x30

} // End of namespace StarTrek

#endif
