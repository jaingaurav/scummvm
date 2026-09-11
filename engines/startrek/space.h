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

	int32 getDiagonal() const {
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

// One of a ship's four weapon hardpoints, 0x18 bytes each from 0x15c in the DOS
// build's ship struct (11dc:1538 and 11dc:15b3 pass the Enterprise's first and last,
// DS:0xd5fa and DS:0xd642, against her R3 at DS:0xd49e).
struct R3Weapon {
	uint32 nextFireFrame; // 0x0: may not fire until the frame counter passes this
	int16 lifetime; // 0x4: frames the projectile lasts before expiring
	int16 speed; // 0x6: muzzle speed, added to the shooter's own velocity
	int16 reload; // 0x8: frames between shots
	Point3 muzzle; // 0xa: emission point, in ship space
	int16 shapeId; // 0x16: copied into the shot R3

	R3Weapon() : nextFireFrame(0), lifetime(0), speed(0), reload(0), shapeId(0) {}
};

// Which face of a ship a shot landed on, as returned by findR3HitSide(). Indexes
// both the shield facings and the damage tables. The values are FUN_2f0d_1442's:
// 0 and 2 on the sign of x (2f0d:157a, 2f0d:1571), 1 and 3 on z (2f0d:17e9,
// 2f0d:17f2), 4 and 5 on y (2f0d:16b6, 2f0d:16ad).
enum R3Side {
	kR3SideStarboard = 0, // +x
	kR3SideAft = 1, // -z
	kR3SidePort = 2, // -x
	kR3SideForward = 3, // +z
	kR3SideUpper = 4, // +y
	kR3SideLower = 5 // -y
};

// The hull absorbs what the others do not, and is system 0: 2f0d:18a3 charges the
// leftover to 0xc8. Systems 2 to 5 back the weapon hardpoints, so knocking one out
// silences the hardpoint it feeds; 11dc:148b starts the bank pointer at DS:0xd56e,
// the Enterprise's system 2, and steps it on by one system a hardpoint (11dc:1549).
// DS:0x11ba lists the ten names in this order.
enum R3SystemType {
	kR3SystemHull = 0,
	kR3SystemBridge = 1,
	kR3SystemPortTorpedoes = 2,
	kR3SystemStarboardTorpedoes = 3,
	kR3SystemPortPhasers = 4,
	kR3SystemStarboardPhasers = 5,
	kR3SystemSensors = 6,
	kR3SystemImpulseEngines = 7,
	kR3SystemPortWarpEngine = 8,
	kR3SystemStarboardWarpEngine = 9,
	kR3NumSystems = 10
};

// Shield facings, six of them from 0xa0 in the DOS build's ship structure, six bytes
// apart (2f0d:1351, 2f0d:1359).
#define NUM_R3_SIDES 6

// Angles are measured in units of 0x400 to the full turn, and ratios are Fixed14.
// The tables built at 2407:0004 are sized to match: 0x101 cosines, 0x81 tangents.
#define FULL_TURN 0x400
#define HALF_TURN (FULL_TURN / 2)
#define QUARTER_TURN (FULL_TURN / 4)
#define EIGHTH_TURN (FULL_TURN / 8)

// An angle in those units as radians, for the trig the port does in floating point.
double r3Radians(int32 units);

// How much of the sky a starfield covers is set as a magnification, the divisor the
// DOS build keeps at DS:0x66: the half angle is a half turn over it, divided at each
// call site (11dc:08f0 for the bridge viewscreen, 11dc:0877 for the full screen one),
// so a larger divisor is a narrower field and a bigger picture. The tactical view and
// the bridge view each force their own as they take the screen (11dc:26fd, 11dc:2727)
// - 45 and 30 degrees - and the '.' and ',' keys move it a step at a time between
// these bounds (11dc:1a36, 11dc:1a09).
#define BRIDGE_VIEW_MAGNIFICATION 6
#define FULL_SCREEN_VIEW_MAGNIFICATION 4
#define MIN_VIEW_MAGNIFICATION 4
#define MAX_VIEW_MAGNIFICATION 8

// Turn rates are counted in a different unit from bearings: 1/1024 of a radian a
// frame, which happens to share the divisor above without being the same thing. The
// DOS build scales a rate by the 16.0 at DS:0x3052 against Fixed14's 0x4000, which
// is this divisor (2407:013d, 2407:0144). What the accumulators hold in their top
// half is a bearing instead, which 2f0d:2869 wraps at a full turn.
#define RATE_UNITS_PER_RADIAN 0x400

// One rendered planet is kept per level of detail; the DOS build has five, inlined
// one per branch at 2d4b:0326 onwards.
#define PLANET_LODS 5

// The scope on the helm console: a 17 by 17 patch (11dc:0cdc) with our own ship in
// the middle and each enemy plotted around it in a color of its own. The DOS build
// positions the sprite by its center at 159,140 (11dc:0c94), not its top left.
#define SCOPE_SIZE 17
#define SCOPE_CENTER_X 159
#define SCOPE_CENTER_Y 140
// How far from the middle a contact dead astern plots (11dc:0e33).
#define SCOPE_RADIUS 16
#define SCOPE_X (SCOPE_CENTER_X - SCOPE_SIZE / 2)
#define SCOPE_Y (SCOPE_CENTER_Y - SCOPE_SIZE / 2)

// The running light under the main viewscreen: a block of one colour that steps
// across the console below it. FUN_11dc_136c fills its pixels with 0xda (11dc:1372)
// from a header that is 7 by 2 (DS:0x156) and places it at 73,107 with priority 2
// (11dc:13a8, 11dc:13a6, 11dc:13a4); FUN_11dc_13e4 steps it eight pixels right at a
// time and wraps after twenty-two steps (11dc:141f, 11dc:142b), which carries it
// to x 241.
#define BRIDGE_SCANNER_WIDTH 7
#define BRIDGE_SCANNER_HEIGHT 2
#define BRIDGE_SCANNER_COLOR 0xda
#define BRIDGE_SCANNER_X 73
#define BRIDGE_SCANNER_Y 107
#define BRIDGE_SCANNER_PITCH 8
#define BRIDGE_SCANNER_STEPS 22

// How long Taraz takes to reach Digifal once the Enterprise is there, in ticks
// (3f59:0429 starts the count, 3f59:0334 runs it down).
#define FEATHER_TARAZ_DELAY 30

// What the damage control parties were last assigned to. A value below kR3NumSystems
// names a single system and kR3RepairShields covers all six facings, both as the DOS
// build pushes them (11dc:2576). kR3RepairNone is ours: the DOS build has no idle
// value because it never clears the order.
enum R3RepairTarget {
	kR3RepairNone = -1,
	kR3RepairShields = 0x7fff
};

// One system (0xc4 in the DOS build, ten in a row: 2f0d:1854, 2f0d:185f) or one
// shield facing (0xa0, six); they share a layout. A bank will not fire below half
// charge (2f0d:0016, 2f0d:001b) and its maxCharge doubles as the damage its
// hardpoint deals (2f0d:0063, 2f0d:0224).
struct R3System {
	int16 fitted; // 0x0: zero if the ship simply does not carry this
	int16 maxCharge; // 0x2
	int16 charge; // 0x4

	R3System() : fitted(0), maxCharge(0), charge(0) {}
};

// Offsets into the ship performance block, which the .dsc supplies as one
// blob at 0x100 in the DOS build's ship structure.
enum R3ShipParam {
	kR3ParamMaxTurnRate = 0x100,
	kR3ParamTurnStep = 0x104,
	kR3ParamMaxThrust = 0x108,
	kR3ParamMaxAccel = 0x10c,
	kR3ParamWantThrust = 0x110,
	kR3ParamSpeedScalar = 0x124
};

// Which of the three attack maneuvers a ship committed to.
enum R3ManeuverId {
	kR3ManeuverLoop = 0,
	kR3ManeuverReverse = 1,
	kR3ManeuverJink = 2
};

struct R3ShapeView {
	Matrix matrix;
	Bitmap *bitmap;
	R3ShapeView() : bitmap(nullptr) {}
};

// Which art set a ship draws with, held in R3::shapeId. The same value indexes the
// pre-rendered views, the analysis silhouettes and the phaser colour below.
enum R3ShipClass {
	kR3ShipEnterprise = 0,
	kR3ShipKlingon = 1,
	kR3ShipOrion = 2,
	kR3ShipRomulan = 3
};

// Which billboard an object draws with, held in R3::shapeId. The first four belong
// to weapons - the .dsc gives a weapon one of them and the shot inherits it - and the
// last four are the named ships and wrecks the approach shots show. All eight are
// arms of the one loader (1972:0b15 bounds-checks the id and 1972:0b21 dispatches it).
enum R3ShotShape {
	kR3ShotTorpedo = 0,
	kR3ShotPhaserBeam = 1,
	kR3ShotPlasma = 2,
	kR3ShotHitFlash = 3,
	kR3BillboardArk7 = 4,		// 1972:0a96
	kR3BillboardDerelict = 5,	// 1972:0ab5
	kR3BillboardMasada = 6,		// 1972:0ad4
	kR3BillboardRepublic = 7	// 1972:0af3
};

// The approach shot: a hundred frames closing on the shape, the step shrinking by two
// a frame from its first value (11dc:3833, 11dc:38cc, 11dc:38d8). Those hundred steps
// come to one less than the run the ship is placed back by (11dc:3824), so she stops
// just short of where she started measuring from.
#define ORBIT_APPROACH_FRAMES 100
#define ORBIT_APPROACH_STEP 197
#define ORBIT_APPROACH_RUN 9801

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
	bool ownsBitmap = false; // bitmap is this object's to free, else a cache's or the caller's

	// Combat state. Ships carry four hardpoints and the charges backing them;
	// projectiles reuse owner/damage/lifetime, which the DOS build overlays on
	// the same bytes (so e.g. 0xa0 is a planet's radius but a shot's shooter).
	// FUN_2f0d_000a fills a new shot's four at 2f0d:020d, 2f0d:021a, 2f0d:0224
	// and 2f0d:024c.
	R3Weapon weapons[4]; // 0x15c, fed by systems[kR3SystemPortTorpedoes + i]
	R3System shields[NUM_R3_SIDES]; // 0xa0, indexed by R3Side
	R3System systems[kR3NumSystems]; // 0xc4
	// What the crew asked for, and what the ship can actually sustain on the
	// power it has. The second of each pair is what the rest of the code reads.
	int16 shieldsRequested = 0; // 0x144
	int16 shieldsUp = 0; // 0x146: with these down a hit goes straight to the systems
	int16 weaponsRequested = 0; // 0x148
	int16 cloakRequested = 0; // 0x1c2
	int16 cloakActive = 0; // 0x1c4
	int16 cloakPhase = 0; // 0x1c6: how far the cloak has faded the ship out
	int16 power = 0; // 0x142: recomputed every frame from the engines
	// Flight controls. The command is what the helm is asking for and the rate
	// is what the ship has actually worked up to; the second chases the first.
	int32 pitchCommand = 0; // 0x114
	int32 yawCommand = 0; // 0x118
	int32 rollCommand = 0; // 0x11c
	int32 pitchRate = 0; // 0x128
	int32 yawRate = 0; // 0x12c
	int32 rollRate = 0; // 0x130

	// How far the ship has turned on each axis since the count was last reset,
	// which is how a maneuver knows when it has come far enough round.
	int32 accumPitch = 0; // 0x134
	int32 accumYaw = 0; // 0x138
	int32 accumRoll = 0; // 0x13c
	int16 maneuverTimer = 0; // 0x140: counts down a frame at a time

	// The attack run. A ship that has closed to the range it likes picks one of
	// three maneuvers and works through it a step at a time.
	int16 attackState = 0; // 0x154: non-zero while a maneuver is running
	int16 maneuverSubState = 0; // 0x15a: which step of it
	int16 maneuverId = 0; // which of the three was chosen
	int32 range = 0; // 0x14c: distance to the ship it is fighting
	int32 closingRate = 0; // 0x150: how fast that range is changing
	int16 retreating = 0; // 0x1cc: set once the ship has taken enough and wants out
	int32 thrust = 0; // 0x120: what is left over to maneuver on
	int16 destroyed = 0; // 0x1c8: set once the hull gives out (2f0d:141d)
	int16 explosionFrame = 0; // 0x1ca: counts the destruction sequence (2f0d:1426)
	// Ship performance, 0x100 to 0x141, read from the .dsc as one block. Only part is
	// understood, so it is kept whole with the known fields named alongside.
	int16 shipParams[33] = {};
	int32 maxAccel = 0; // 0x10c: caps how fast speedScalar may change in one frame
	int32 speedScalar = 0; // 0x124: signed speed along the ship's own forward axis
	int16 cloakDevice = 0; // 0x1c0: non-zero on ships that can cloak
	int32 preferredRange = 0; // 0x1bc: the range this ship likes to fight at
	int16 weaponsArmed = 0; // 0x14a: hardpoints stay cold while this is clear (2f0d:0050)
	R3 *owner = nullptr; // 0xa0: for a projectile, the ship that fired it
	int16 damage = 0; // 0xa4: what a hit takes off the target
	int16 lifetime = 0; // 0xa2: counts down each frame; the projectile dies at zero
	int16 beamColor = 0; // 0xa6: base color a phaser beam is drawn in
};

// Maximum number of stars visible at once in the starfields
#define NUM_STARS 16

// Maximum number of R3 objects in space at once
#define NUM_SPACE_OBJECTS 0x30

} // End of namespace StarTrek

#endif
