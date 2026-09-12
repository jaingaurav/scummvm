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

#include "startrek/resource.h"
#include "startrek/bridge.h"
#include "startrek/startrek.h"

#include "common/algorithm.h"

namespace StarTrek {

double r3Radians(int32 units) {
	return units * 2.0 * M_PI / FULL_TURN;
}

void StarTrekEngine::initStarfieldPosition() {
	_starfieldPosition = Point3(0, 0, 0);
	_someMatrix = initMatrix();
}

// Fixed14's scale, which the DOS build keeps as a double at DS:0x3044.
#define FIXED14_ONE (1 << 14)

// The DOS build fills both tables at startup (2407:0004), adding the step at
// DS:0x303c to an accumulator rather than multiplying an index (2407:002b), and
// scaling through ftol, which truncates. Both details are load bearing.
void StarTrekEngine::initR3AngleTables() {
	const double step = 0.00613592315234375;	// DS:0x303c
	double angle = 0.0;
	for (int i = 0; i <= EIGHTH_TURN; i++, angle += step)
		_r3TanTable[i] = (int16)(tan(angle) * FIXED14_ONE);

	angle = 0.0;
	for (int i = 0; i <= QUARTER_TURN; i++, angle += step)
		_r3CosTable[i] = (int16)(cos(angle) * FIXED14_ONE);
}


// FUN_1972_0028 keeps the center (DS:0xd776) and the half extents (DS:0x8adc) as well
// as the rect.
void StarTrekEngine::initStarfield(int16 x, int16 y, int16 width, int16 height, int16 viewHalfAngle) {
	_starfieldCenterX = (x + width) / 2;
	_starfieldCenterY = (y + height) / 2;
	_starfieldHalfWidth = (width - x + 1) / 2;
	_starfieldHalfHeight = (height - y + 1) / 2;

	// The bounds are inclusive: FUN_1972_019b takes the viewport's width as
	// DS:0xd6a6 - DS:0xd6a2 + 1 and its height as DS:0xd6a8 - DS:0xd6a4 + 1
	// (1972:01e6, 1972:01f3). Common::Rect is exclusive, so add the pixel back.
	_starfieldRect.left = _starfieldCenterX - _starfieldHalfWidth;
	_starfieldRect.right = _starfieldCenterX + _starfieldHalfWidth + 1;
	_starfieldRect.top = _starfieldCenterY - _starfieldHalfHeight;
	_starfieldRect.bottom = _starfieldCenterY + _starfieldHalfHeight + 1;

	for (uint i = 0; i < ARRAYSIZE(_starList); i++) {
		_starList[i].active = false;
		_starList[i].pos = Point3(0, 0, 0);
	}
	// How far the camera has to sit from the viewport for it to cover the half angle
	// asked for. The DOS build reads the tangent without a bounds check (2407:03a3)
	// and divides by it (3a22:0227), so keeping the angle in range is the caller's
	// job.
	assert(viewHalfAngle > 0 && viewHalfAngle <= EIGHTH_TURN);
	_starfieldCameraDistance = (int16)(((int32)_starfieldHalfWidth << 14) / _r3TanTable[viewHalfAngle]);

	_flt_50898 = 50.0;
}

// Port side: the DOS build guards its DelR3 on the object's own type (11dc:393d).
bool StarTrekEngine::hasR3(R3 *r3) {
	return Common::find(_r3List, _r3List + NUM_SPACE_OBJECTS, r3) != _r3List + NUM_SPACE_OBJECTS;
}

void StarTrekEngine::addR3(R3 *r3) {
	for (int i = 0; i < NUM_SPACE_OBJECTS; i++) {
		if (_r3List[i] == nullptr) {
			_r3List[i] = r3;
			return;
		}
	}

	error("addR3: out of shapes.");
}

void StarTrekEngine::delR3(R3 *r3) {
	freeR3ShapeView(r3);

	for (int i = 0; i < NUM_SPACE_OBJECTS; i++) {
		if (_r3List[i] == r3) {
			_r3List[i] = nullptr;
			r3->objectType = kR3ObjectNone;
			return;
		}
	}

	error("delR3: shape not found.");
}

void StarTrekEngine::clearStarfieldPixels() {
	_gfx->fillBackgroundRect(_starfieldRect, 0);
}

void StarTrekEngine::drawStarfield() {
	// Stars scatter through a box half again the size of the viewport and centred
	// on it, at eight times the camera distance.
	int16 spreadX = ((_starfieldHalfWidth * 3) >> 1);
	int16 halfSpreadX = spreadX / 2;
	int16 spreadY = ((_starfieldHalfHeight * 3) >> 1);
	int16 halfSpreadY = spreadY / 2;
	int16 depth = _starfieldCameraDistance << 3;

	loadStarBitmaps();

	for (int i = 0; i < NUM_STARS; i++) {
		Star *star = &_starList[i];
		Bitmap *bitmap = _starBitmaps[i];

		if (!star->active) {
			// The scatter takes the remainder of the divide, DX after the IDIV at
			// 33dd:0121 and 33dd:0130, not the quotient.
			int16 offsetX = getRandomWord() % spreadX - halfSpreadX;
			int16 offsetY = getRandomWord() % spreadY - halfSpreadY;
			Point3 point = constructPoint3ForStarfield(offsetX, offsetY, depth);
			star->pos = matrixMult(_starPositionMatrix, point) + _starfieldPosition;
			star->active = true;
		}

		Point3 p = star->pos - _starfieldPosition;
		Point3 point2 = matrixMult(p, _starPositionMatrix);

		if (point2.z > _flt_50898 && point2.z < 0x3fff
		        && abs(point2.x) < point2.z && abs(point2.y) < point2.z) {

			int16 x = _starfieldCenterX + scaleSpacePosition(point2.x, point2.z);
			int16 y = _starfieldCenterY - scaleSpacePosition(point2.y, point2.z);

			Common::Rect starRect(x, y, x + bitmap->width, y + bitmap->height);
			Common::Rect drawRect = _starfieldRect.findIntersectingRect(starRect);

			if (!drawRect.isEmpty())
				_gfx->drawBitmapToBackground(starRect, drawRect, bitmap);
		} else {
			star->active = false;
		}
	}
}

// 33dd:007e fetches stars.shp once a frame outside the 16-star loop and 33dd:00cb
// rewinds every sixteenth star, so star i always draws with shape i.
void StarTrekEngine::loadStarBitmaps() {
	if (_starBitmaps[0] != nullptr)
		return;

	Common::MemoryReadStreamEndian *file = _resource->loadFile("stars.shp");
	for (int i = 0; i < NUM_STARS; i++)
		_starBitmaps[i] = new Bitmap(file, false);
	delete file;
}

bool compareR3Objects(R3 *obj1, R3 *obj2) {
	// The comparison is on the whole 32-bit distance, subtracted in halves
	// (1972:0492, 1972:0495), and answers 1 when the first is the nearer (1972:04b5).
	return obj1->viewDistance > obj2->viewDistance;
}

// How many pictures a ship's destruction runs through: the DOS build stops once the
// counter passes 45 (1972:0554). The data holds them as bigexp00 to bigexp45.
#define EXPLOSION_FRAMES 46

// FUN_1972_04dd.
void StarTrekEngine::updateStarfieldAndShips(bool drawStatic) {
	bool enterpriseDestroyed = false;

	_starfieldSprite.bitmapChanged = true;
	_starPositionMatrix = _someMatrix.invert();
	clearStarfieldPixels();
	drawStarfield();

	updateR3Ships();

	int numObjects = 0;
	for (int i = 0; i < NUM_SPACE_OBJECTS; i++) {
		R3 *r3 = _r3List[i];
		if (r3 == nullptr)
			continue;
		r3->field34 = 0;

		r3->pos.x += r3->speed.x;
		r3->pos.y += r3->speed.y;
		r3->pos.z += r3->speed.z;

		// Only objects from the projectile pool are shots; billboards share objectType.
		if (r3 >= _r3Projectiles && r3 < _r3Projectiles + ARRAYSIZE(_r3Projectiles)) {
			updateR3Projectile(r3);
			if (_r3List[i] != r3)
				continue;
		}

		switch (r3->objectType) {
		case kR3ObjectPlanet:
			r3 = placeR3InView(r3);
			break;
		case kR3ObjectShip:
			if (r3->destroyed == 0) {
				updateR3Cloak(r3);
				r3 = placeR3InView(r3);
			} else if (++r3->explosionFrame < EXPLOSION_FRAMES) {
				// The explosion takes the ship's place, twice as wide and at twice
				// the scale from the halfway point (1972:0598, 1972:05b4).
				R3 *ship = r3;
				int16 savedRadius = ship->boundRadius, savedScale = ship->scale;
				bool grown = (ship->explosionFrame >= 24);
				ship->scale = grown ? 12 : 6;
				ship->boundRadius = savedRadius * (grown ? 2 : 1);
				r3 = placeR3InView(ship);
				ship->boundRadius = savedRadius;
				ship->scale = savedScale;
			} else {
				if (r3 == &_enterpriseR3) {
					enterpriseDestroyed = true;
				} else {
					delR3(r3);
					r3->objectType = kR3ObjectNone;
				}
				r3 = nullptr;
			}
			break;
		case kR3ObjectBillboard:
			r3 = placeR3InView(r3);
			break;
		default:
			break;
		}

		if (r3 != nullptr)
			_orderedR3List[numObjects++] = r3;
	}

	if (numObjects != 0) {
		Common::sort(_orderedR3List, _orderedR3List + numObjects, &compareR3Objects);

		for (int i = 0; i < numObjects; i++) {
			R3 *r3 = _orderedR3List[i];
			r3->field34 = 1;

			switch (r3->objectType) {
			case kR3ObjectPlanet:
				drawR3Shape(r3);
				break;
			case kR3ObjectShip:
				if (r3->destroyed == 0) {
					drawR3Shape(r3);
				} else {
					// The ship stays visible inside the explosion at first (1972:06f2).
					if (r3->explosionFrame < 21)
						drawR3Shape(r3);

					// loadR3Explosion() picks its frame from explosionFrame, so only the
					// type (1972:0725) and the scale need standing in for the blast; the
					// DOS build also parks shapeId at 4 for its own loader (1972:072d),
					// and widens the blast halfway through (1972:0735).
					int16 savedType = r3->objectType, savedScale = r3->scale;
					r3->objectType = kR3ObjectExplosion;
					r3->scale = (r3->explosionFrame >= 24) ? 12 : 6;
					drawR3Shape(r3);
					r3->objectType = savedType;
					r3->scale = savedScale;
				}
				break;
			case kR3ObjectBillboard:
				// The DOS build draws phasers through a dedicated beam routine.
				if (r3->shapeId == kR3ShotPhaserBeam)
					drawR3PhaserBeam(r3);
				else
					drawR3Shape(r3);
				break;
			default:
				break;
			}
		}
	}

	if (enterpriseDestroyed) {
		// The '#' before the tag is the DOS build's: 1972:07d5 pushes DS:0x2bc9.
		showTextbox("", "#GENE\\SPACE000#The Enterprise has been destroyed!", 20, 20, TEXTCOLOR_YELLOW, 0);
		showGameOverMenu();
	}

	// FUN_1972_019b, gated by the sensor roll in handleBridgeEvents. 1972:07f1
	// suppresses the static once the Enterprise is destroyed.
	if (drawStatic && _enterpriseR3.destroyed == 0)
		drawViewscreenStatic();
}

// Static when sensors.charge < rand() % sensors.maxCharge: 11dc:1e41 draws the
// number, 11dc:1e47 divides it by maxCharge and 11dc:1e4b compares the charge.
bool StarTrekEngine::rollViewscreenStatic() {
	const R3System &sensors = _enterpriseR3.systems[kR3SystemSensors];
	return sensors.maxCharge > 0 && sensors.charge < getRandomWord() % sensors.maxCharge;
}

// A random static frame tiled across the viewscreen. FUN_1972_019b.
void StarTrekEngine::drawViewscreenStatic() {
	Bitmap *staticBitmap = new Bitmap(_resource->loadBitmapFile(Common::String::format("static%d", getRandomWord() % 5)));

	byte *background = _gfx->getBackgroundPixels();
	int vsLeft = _starfieldRect.left, vsTop = _starfieldRect.top;
	int vsWidth = _starfieldRect.width(), vsHeight = _starfieldRect.height();
	int sw = staticBitmap->width, sh = staticBitmap->height;

	for (int sr = 0; sr < sh; sr++) {
		for (int sc = 0; sc < sw; sc++) {
			byte pixel = staticBitmap->pixels[sr * sw + sc];
			if (pixel == 0)
				continue;
			for (int y = sr; y < vsHeight; y += sh)
				for (int x = sc; x < vsWidth; x += sw)
					background[(vsTop + y) * SCREEN_WIDTH + (vsLeft + x)] = pixel;
		}
	}

	delete staticBitmap;
}

// Turn the object into the camera's frame and work out where it lands on
// screen, or return nothing if it is out of view (1972:0804).
R3 *StarTrekEngine::placeR3InView(R3 *r3) {
	r3->matrix2 = r3->matrix;
	r3->viewPos = r3->pos;
	r3->viewPos -= _starfieldPosition;
	r3->viewDistance = r3->viewPos.getDiagonal();
	Point3 point = matrixMult(r3->viewPos, _starPositionMatrix);
	r3->viewPos = point;

	if (isR3InView(r3)) {
		if (r3->objectType >= kR3ObjectPlanet && r3->objectType <= kR3ObjectBillboard)
			r3->matrix2 *= _starPositionMatrix;
		r3->screenX = _starfieldCenterX + scaleSpacePosition(r3->viewPos.x, r3->viewPos.z);
		r3->screenY = _starfieldCenterY - scaleSpacePosition(r3->viewPos.y, r3->viewPos.z);
		return r3;
	} else
		return nullptr;
}

// Ships are drawn from pre-rendered views rather than from a 3D model. The set of
// views is chosen by R3::shapeId; the DOS build keeps four pointers at DS:0x03b2
// (1972:0e09) to the same names in upper case.
static const char *const r3ShapePrefixes[] = {
	"ent",		// Enterprise
	"kling",	// Klingon
	"orion",	// Orion
	"rom"		// Romulan
};

// Sub-pixel offsets for magnified objects, in eighths of a pixel, bit-reversed. The
// DOS build keeps them as bytes at DS:0x03ba and indexes them modulo 8 (1972:26f2).
static const int16 r3DitherOffsets[8] = { 0x00, 0x80, 0x40, 0xc0, 0x20, 0xa0, 0x60, 0xe0 };

// Which pre-rendered picture of a ship was shot from a given direction, by
// [azimuth][elevation]. Both axes step 30 degrees: twelve azimuths around the
// ship, seven elevations from nose-on to tail-on. The 0x8000 bit means the
// picture is drawn mirrored, which is how the far half of the circle reuses the
// near half. The first and last columns look straight along the ship's axis, so
// they are the same from every azimuth and are never mirrored. The DOS build holds
// this at DS:0x0dc4 as 24 rows of 13 words (1972:0de4, 1972:0de7) and samples every
// other row (1972:0de2) and column (1972:0def, 1972:0df1).
static const uint16 r3ShipViews[12][7] = {
	//   0     30      60      90     120     150     180   elevation
	{ 0x0000, 0x0002, 0x0004, 0x0006, 0x0008, 0x000a, 0x000c },	//   0 deg
	{ 0x0000, 0x0022, 0x0024, 0x0026, 0x0028, 0x002a, 0x000c },	//  30 deg
	{ 0x0000, 0x0042, 0x0044, 0x0046, 0x0048, 0x004a, 0x000c },	//  60 deg
	{ 0x0000, 0x0062, 0x0064, 0x0066, 0x0068, 0x006a, 0x000c },	//  90 deg
	{ 0x0000, 0x0082, 0x0084, 0x0086, 0x0088, 0x008a, 0x000c },	// 120 deg
	{ 0x0000, 0x00a2, 0x00a4, 0x00a6, 0x00a8, 0x00aa, 0x000c },	// 150 deg
	{ 0x0000, 0x00c2, 0x00c4, 0x00c6, 0x00c8, 0x00ca, 0x000c },	// 180 deg
	{ 0x0000, 0x80a2, 0x80a4, 0x80a6, 0x80a8, 0x80aa, 0x000c },	// 210 deg, mirrored
	{ 0x0000, 0x8082, 0x8084, 0x8086, 0x8088, 0x808a, 0x000c },	// 240 deg, mirrored
	{ 0x0000, 0x8062, 0x8064, 0x8066, 0x8068, 0x806a, 0x000c },	// 270 deg, mirrored
	{ 0x0000, 0x8042, 0x8044, 0x8046, 0x8048, 0x804a, 0x000c },	// 300 deg, mirrored
	{ 0x0000, 0x8022, 0x8024, 0x8026, 0x8028, 0x802a, 0x000c }	// 330 deg, mirrored
};

// num over den as a Fixed14 fraction. The two lookups below search tables of Fixed14
// values, so the ratio handed to them has to be in the same format.
static int32 fixed14Ratio(int32 num, int32 den) {
	if (den == 0)
		return 0;
	return (int32)(((int64)num << 14) / den);
}

// FUN_2407_0468: the direction of (x, z) in 1024ths of a turn. It searches the tangent
// table rather than calling atan2, so the answer lands on the same step the DOS build
// lands on, which is what picks the pre-rendered view below. Only the first eighth of
// the circle is tabulated: the ratio is always the shorter side over the longer, and
// the signs of the inputs then place the answer in the right octant.
int32 StarTrekEngine::r3Atan2(int32 x, int32 z) {
	if (x == 0 && z == 0)
		return 0;

	int zSign = (z < 0) ? -1 : 0;
	int xSign = (x < 0) ? -1 : 0;
	int32 ax = ABS(x), az = ABS(z);

	// Divide the smaller by the larger so the ratio always lands inside the table.
	bool zIsSmaller = (az <= ax);
	int32 ratio = zIsSmaller ? fixed14Ratio(az, ax) : fixed14Ratio(ax, az);

	int lo = 0, hi = EIGHTH_TURN, mid = 0;
	while (lo <= hi) {
		mid = (lo + hi) >> 1;
		if (ratio < _r3TanTable[mid])
			hi = mid - 1;
		else if (ratio > _r3TanTable[mid])
			lo = mid + 1;
		else
			break;
	}

	int32 angle = mid;
	if (zIsSmaller) {
		if (zSign == 0 && xSign == 0)
			angle = QUARTER_TURN - angle;
		else if (zSign == -1 && xSign == 0)
			angle = angle + QUARTER_TURN;
		else if (zSign == -1 && xSign == -1)
			angle = -QUARTER_TURN - angle;
		else
			angle = angle - QUARTER_TURN;
	} else if (zSign != 0 || xSign != 0) {
		if (zSign == 0 && xSign == -1)
			angle = -angle;
		else if (zSign == -1 && xSign == 0)
			angle = HALF_TURN - angle;
		else
			angle = angle - HALF_TURN;
	}
	return angle;
}

// FUN_2407_06e4: the angle whose cosine is the Fixed14 ratio, in 1024ths of a turn,
// from zero to a half turn. A table search for the same reason as above; the table
// falls from a cosine of one to zero, so its comparisons run the opposite way.
int32 StarTrekEngine::r3Acos(int32 ratio) {
	int sign = 1;
	if (ratio < 0) {
		sign = -1;
		ratio = -ratio;
	}

	int lo = 0, hi = QUARTER_TURN, mid = 0;
	while (lo <= hi) {
		mid = (lo + hi) >> 1;
		if (ratio < _r3CosTable[mid])
			lo = mid + 1;
		else if (ratio > _r3CosTable[mid])
			hi = mid - 1;
		else
			break;
	}

	if (sign < 0)
		return HALF_TURN - mid;
	return mid;
}

// Load the view matching the ship's orientation into r3->bitmap. The shapeId != 4
// arm of 1972:0b83, whose file read is FUN_2b1e_0843.
void StarTrekEngine::loadR3ShapeView(R3 *r3) {
	r3->bitmap = nullptr;

	if (r3->shapeId < 0 || r3->shapeId >= ARRAYSIZE(r3ShapePrefixes))
		return;

	// Work out where the camera is relative to the ship, in the ship's own frame,
	// and pick the view that was rendered from that direction.
	Point3 toCamera;
	toCamera.x = -r3->viewPos.x;
	toCamera.y = -r3->viewPos.y;
	toCamera.z = -r3->viewPos.z;
	Point3 local = matrixMult(r3->matrix2, toCamera);

	// Half a bucket, so the division picks the nearest of the twelve azimuths.
	int32 azimuth = r3Atan2(local.x, local.z) + FULL_TURN / 24;
	azimuth %= FULL_TURN;
	if (azimuth < 0)
		azimuth += FULL_TURN;
	int azIndex = (int)((azimuth * 12) / FULL_TURN);
	azIndex = CLIP(azIndex, 0, 11);

	int32 distance = r3->viewDistance;
	int32 elevation = r3Acos(fixed14Ratio(local.y, distance ? distance : 1));
	int elevIndex = (int)((elevation * 6 + QUARTER_TURN) / HALF_TURN);
	elevIndex = CLIP(elevIndex, 0, 6);

	uint16 view = r3ShipViews[azIndex][elevIndex];
	r3->mirrored = (view & 0x8000) != 0;
	int viewIndex = (view & 0x7fff) >> 1;

	Common::String filename = Common::String::format("%s%02x.r3s", r3ShapePrefixes[r3->shapeId], viewIndex);
	if (!_r3ViewCache.contains(filename)) {
		R3ShapeView entry;
		Common::MemoryReadStreamEndian *stream = _resource->loadFile(filename, 0, false);
		if (stream != nullptr) {
			// The file begins with the orientation this view was rendered from, which is
			// what lets the drawing code work out how the ship should sit on screen.
			for (int row = 0; row < 3; row++)
				for (int col = 0; col < 3; col++)
					entry.matrix[row][col] = Fixed14::fromRaw(stream->readSint16());
			// The bitmap itself starts partway into the file.
			stream->seek(0x24);
			entry.bitmap = new Bitmap(stream);
		}
		_r3ViewCache.setVal(filename, entry);
	}
	const R3ShapeView &cached = _r3ViewCache[filename];
	if (cached.bitmap == nullptr)
		return;

	r3->viewMatrix = cached.matrix;
	// Mirrored views reflect the rendered orientation rather than the pixels.
	if (r3->mirrored) {
		r3->viewMatrix[0][1] = -r3->viewMatrix[0][1];
		r3->viewMatrix[0][2] = -r3->viewMatrix[0][2];
		r3->viewMatrix[1][0] = -r3->viewMatrix[1][0];
		r3->viewMatrix[2][0] = -r3->viewMatrix[2][0];
	}
	r3->bitmap = cached.bitmap;
}

// Planet surfaces are built by midpoint displacement (FUN_2d4b_0e6e) and wrapped
// onto a sphere using the tables in planet.dat, seeded per system.
// The generated surface is 128 by 128, which is the 0x4000 entries the sphere table
// indexes (2d4b:066f steps it a row per latitude and a texel per longitude).
#define PLANET_TEX_SIZE 128
#define PLANET_TEX_MASK 0x3fff
#define PLANET_SPHERE_MASK 0x3fff // the 0x4000-byte sphere table

// planet.dat starts with the 0x4000-byte sphere table, then one disc table per level of
// detail, size*size 16-bit entries each. The DOS build has no table for this: it inlines
// the five offset/size/divisor triples as immediates, one per branch, at 2d4b:0326,
// 2d4b:0377, 2d4b:03db, 2d4b:0432 and 2d4b:045e.
struct PlanetLod {
	uint32 offset;
	int16 size;
	int16 divisor; // the planet is drawn at radius / divisor at this level
};
static const PlanetLod planetLods[] = {
	{ 0x4000, 11, 1 }, { 0x40f2, 21, 2 }, { 0x4464, 31, 3 }, { 0x4be6, 41, 4 }, { 0x5908, 61, 6 }
};
static_assert(ARRAYSIZE(planetLods) == PLANET_LODS, "one rendered planet per level of detail");

// Surface colours for a generated planet: one row per planet class, then one of
// 25 height bands. The DOS build holds this at 4472:0000 as rows of 25 words and
// stores only the low byte (2d4b:126c); 2d4b:0e7f clamps the class to 21, which
// fixes the row count at 22. Several rows run up and back down rather than
// ramping. Classes 1 to 5 are unreachable: the named planets use 0 and 6 to 18
// (FUN_3383_0008), a random encounter 6 to 21 (2d4b:0d3d).
static const byte planetSurfaceColors[22][25] = {
	// 0  Strahkeer
	{ 0x73, 0x6e, 0x69, 0x64, 0xa2, 0xa3, 0xa4, 0xa5, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xcb, 0xca, 0xc9, 0xc8, 0xc7, 0xc6, 0xc5, 0xc4, 0xc3 },
	// 1  unused
	{ 0x63, 0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xc8, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0xa7, 0x9d, 0x9e, 0xaf, 0xae, 0xad },
	// 2  unused
	{ 0x8c, 0x8b, 0x8a, 0x89, 0x88, 0x87, 0x86, 0x85, 0x84, 0x83, 0x82, 0x81, 0x80, 0x7f, 0x80, 0x81, 0x82, 0x1d, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae },
	// 3  unused
	{ 0x78, 0xd8, 0xd9, 0xda, 0xdb, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9c, 0x9d, 0x9e, 0x9f, 0x22, 0xa9, 0xab, 0xac, 0xad },
	// 4  unused
	{ 0x8b, 0x89, 0x87, 0x86, 0x85, 0x84, 0x83, 0x07, 0x23, 0x0a, 0x0b, 0x28, 0x2e, 0x5f, 0x5a, 0xb0, 0xb1, 0x55, 0xb4, 0x38, 0x25, 0x22, 0xa9, 0xab, 0xac },
	// 5  unused
	{ 0x8a, 0x88, 0x86, 0x4a, 0x48, 0x49, 0x46, 0x45, 0x41, 0x3f, 0x05, 0x24, 0x0b, 0x28, 0x2e, 0x5f, 0x5a, 0x42, 0xc6, 0x25, 0x22, 0xa9, 0xab, 0xac, 0xad },
	// 6  Centurius
	{ 0x8c, 0x8b, 0x8a, 0x89, 0x88, 0x87, 0x86, 0x85, 0x84, 0x83, 0x82, 0x81, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x88, 0x89, 0x8a, 0x8b },
	// 7  Elasi Prime, Argos IV
	{ 0xa5, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xbf, 0xbe, 0xbd, 0xbc, 0xbb, 0xba, 0xb9, 0xb8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xaf },
	// 8  Digifal
	{ 0xa4, 0xa3, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa6, 0xa5, 0xa4, 0xa3, 0xa2, 0xa3, 0xa4, 0xa3, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa6, 0xa5, 0xa4 },
	// 9  Pollux, Christgen
	{ 0x89, 0x8a, 0x8b, 0x8c, 0x63, 0x31, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0xbf, 0xbe, 0xbd, 0xbc, 0xbb, 0xba, 0xb9, 0xb8, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xae },
	// 10 Cameron's Star, Omega Maelstrom; also the startup default
	{ 0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0x9e, 0x9d, 0x9c, 0x9b, 0x9a, 0x99, 0x98, 0x97, 0x96 },
	// 11 Ark 7, Alpha Proxima
	{ 0xaf, 0x01, 0x01, 0x80, 0x80, 0x01, 0x01, 0xa7, 0x01, 0x01, 0x80, 0x80, 0x01, 0x01, 0xaf, 0x01, 0x01, 0x80, 0x80, 0x01, 0x01, 0xb7, 0x01, 0x01, 0x80 },
	// 12 Harlequin, Shiva Omicron
	{ 0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf, 0xce, 0xcd, 0xcc, 0xcb, 0xca, 0xc9, 0xc8, 0xc7, 0xc6 },
	// 13 Tri-Rho Nautica
	{ 0xac, 0xab, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xae, 0xad, 0xac, 0xab, 0xaa, 0xab, 0xac, 0xab, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xae, 0xad, 0xac },
	// 14 Hrakkour, Beta Myamid
	{ 0xb4, 0xb3, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb6, 0xb5, 0xb4, 0xb3, 0xb2, 0xb3, 0xb4, 0xb3, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb6, 0xb5, 0xb4 },
	// 15 Sirius
	{ 0x79, 0x78, 0xd8, 0xd9, 0xda, 0xdb, 0xb0, 0xdb, 0xda, 0xd9, 0xd8, 0x78, 0x79, 0x78, 0xd8, 0xd9, 0xda, 0xdb, 0xb0, 0xdb, 0xda, 0xd9, 0xd8, 0x78, 0x79 },
	// 16 Sigma Zhukova
	{ 0x8c, 0x8c, 0x8c, 0x8c, 0x63, 0x63, 0x63, 0x31, 0x31, 0x63, 0x63, 0x63, 0x8c, 0x8c, 0x8c, 0x8c, 0x63, 0x63, 0x63, 0x31, 0x31, 0x63, 0x63, 0x63, 0x8c },
	// 17 Castor
	{ 0x6e, 0x69, 0x69, 0xa1, 0xa1, 0xa1, 0xa2, 0xa1, 0xa1, 0xa1, 0x69, 0x69, 0x6e, 0x69, 0x69, 0xa1, 0xa1, 0xa1, 0xa2, 0xa1, 0xa1, 0xa1, 0x69, 0x69, 0x6e },
	// 18 Harrapa
	{ 0xbc, 0xbb, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xbe, 0xbd, 0xbc, 0xbb, 0xba, 0xbb, 0xbc, 0xbb, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xbe, 0xbd, 0xbc },
	// 19 random encounters only
	{ 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd0 },
	// 20 random encounters only
	{ 0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe0 },
	// 21 random encounters only
	{ 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef, 0xe8 }
};

namespace {

class PlanetSurface {
public:
	PlanetSurface(int16 dim, Common::RandomSource &rnd) : _dim(dim), _rnd(rnd) {
		_height = new int16[dim * dim]();
	}
	~PlanetSurface() { delete[] _height; }

	void generate() {
		displace(0, 0, _dim, 0);
		displace(0, 0, 0, _dim);
		subdivide(0, 0, _dim, _dim);
	}

	void toPixels(byte *dest, int planetClass) {
		int16 lo = 0x7fff, hi = -0x8000;
		for (int i = 0; i < _dim * _dim; i++) {
			lo = MIN(lo, _height[i]);
			hi = MAX(hi, _height[i]);
		}
		for (int i = 0; i < _dim * _dim; i++)
			dest[i] = planetSurfaceColors[planetClass][((_height[i] - lo) * 25) / ((hi - lo) + 1)];
	}

private:
	// Displace the midpoint of a line, then each half. The far endpoint wraps, so the
	// surface tiles around the sphere.
	void displace(int16 x1, int16 y1, int16 x2, int16 y2) {
		int16 dx = (int16)(x2 - x1) >> 1;
		int16 dy = (int16)(y2 - y1) >> 1;
		int16 startHeight = _height[(x1 * _dim + y1) % (_dim * _dim)];
		int16 endHeight = _height[((((_dim - 1) & x2) * _dim) + ((_dim - 1) & y2)) % (_dim * _dim)];
		_height[((x1 + dx) * _dim + y1 + dy) % (_dim * _dim)] =
			(int16)((startHeight + endHeight) / 2 + ((int16)_rnd.getRandomNumber(0x7fff) - 0x4000) % (dx + dy));
		if (dx + dy > 1) {
			displace(x1, y1, x1 + dx, y1 + dy);
			displace(x1 + dx, y1 + dy, x2, y2);
		}
	}

	void subdivide(int16 x1, int16 y1, int16 x2, int16 y2) {
		int16 hx = (x2 - x1) >> 1;
		int16 hy = (y2 - y1) >> 1;
		displace(x1, y1 + hy, x2, y1 + hy);
		if (hx + hy > 2) {
			displace(x1 + hx, y1, x1 + hx, y1 + hy);
			displace(x1 + hx, y1 + hy, x1 + hx, y2);
		}
		if (hx + hy > 3) {
			subdivide(x1, y1, x1 + hx, y1 + hy);
			subdivide(x1 + hx, y1, x2, y1 + hy);
			subdivide(x1, y1 + hy, x1 + hx, y2);
			subdivide(x1 + hx, y1 + hy, x2, y2);
		}
	}

	int16 _dim;
	int16 *_height;
	Common::RandomSource &_rnd;
};

} // End of anonymous namespace

// Build the planet image for its current direction into r3->bitmap. FUN_2d4b_0008,
// which the planet's loader hook FUN_2d4b_0e10 calls (2d4b:0e31).
void StarTrekEngine::renderR3Planet(R3 *r3) {
	r3->bitmap = nullptr;

	// The sphere tables are the same for every planet, so they are only read once.
	if (_planetData == nullptr) {
		Common::MemoryReadStreamEndian *datFile = _resource->loadFile("planet.dat", 0, false);
		if (datFile == nullptr)
			return;
		const PlanetLod &last = planetLods[ARRAYSIZE(planetLods) - 1];
		if (datFile->size() < (int64)(last.offset + last.size * last.size * 2))
			error("planet.dat is too short");
		_planetData = new byte[datFile->size()];
		datFile->read(_planetData, datFile->size());
		delete datFile;
	}
	const byte *planetData = _planetData;

	// A planet's surface is fixed for its system, so regenerate only when the seed
	// or class changes.
	int32 textureKey = ((uint16)r3->planetSeed << 8) | (r3->planetClass & 0xff);
	if (_planetTexture == nullptr || _planetTextureKey != textureKey) {
		if (_planetTexture == nullptr)
			_planetTexture = new byte[PLANET_TEX_SIZE * PLANET_TEX_SIZE];
		_planetRandom.setSeed(r3->planetSeed);
		PlanetSurface surface(PLANET_TEX_SIZE, _planetRandom);
		surface.generate();
		surface.toPixels(_planetTexture, CLIP<int>(r3->planetClass, 0, 21));
		_planetTextureKey = textureKey;
	}

	// Nearer planets use a finer table, scaled down by the same factor to keep size;
	// FUN_2d4b_0008 picks the level.
	int32 threshold = (int32)r3->planetRadius * _starfieldCameraDistance;
	int32 z = r3->viewPos.z;
	int lod = 0;
	while (lod < ARRAYSIZE(planetLods) - 1 && z < threshold / (lod + 1))
		lod++;
	int16 size = planetLods[lod].size;
	r3->scale = r3->planetRadius / planetLods[lod].divisor;

	// Which part of the surface faces the camera.
	Point3 toCamera;
	toCamera.x = -r3->viewPos.x;
	toCamera.y = -r3->viewPos.y;
	toCamera.z = -r3->viewPos.z;
	Point3 local = matrixMult(r3->matrix2, toCamera);
	int32 distance = r3->viewDistance ? r3->viewDistance : 1;
	int32 lon = r3Atan2(local.x, local.z) * 128 / FULL_TURN;
	int32 lat = r3Acos(fixed14Ratio(local.y, distance)) * 128 / FULL_TURN;
	// FUN_2d4b_0008 masks both to 0x7f (2d4b:0664, 2d4b:0668) and shifts each left by
	// seven (2d4b:066f, 2d4b:0678): one row each. The extra factor of two for the
	// sphere table's 16-bit entries is folded in here. Only the longitude changes as
	// the planet spins.
	int32 lonOffset = (lon & 0x7f) * PLANET_TEX_SIZE;
	int32 latOffset = (lat & 0x7f) * PLANET_TEX_SIZE * 2;

	if (_planetBitmaps[lod] == nullptr)
		_planetBitmaps[lod] = new Bitmap(size, size);
	Bitmap *bitmap = _planetBitmaps[lod];
	bitmap->xoffset = (size - 1) / 2;
	bitmap->yoffset = (size - 1) / 2;

	const byte *lodTable = planetData + planetLods[lod].offset;
	for (int i = 0; i < size * size; i++) {
		int16 entry = (int16)READ_LE_UINT16(lodTable + i * 2);
		int16 sphereOffset = (int16)(entry + latOffset);
		if (sphereOffset < 0) {
			// Off the edge of the disc.
			bitmap->pixels[i] = 0;
		} else {
			uint16 texel = READ_LE_UINT16(planetData + (sphereOffset & PLANET_SPHERE_MASK));
			bitmap->pixels[i] = _planetTexture[(texel + lonOffset) & PLANET_TEX_MASK];
		}
	}

	r3->bitmap = bitmap;
}

// Billboard bitmap by weapon type. Torpedoes alternate two frames, impact flashes
// run four, and Romulan plasma cycles on the frame counter while scaling up. The DOS
// build keeps the names with a digit to overwrite: "expl0X" at DS:0x2bfc, "shotX" at
// DS:0x2c07 and "plasm0" at DS:0x2c11, each followed by its extension. It is
// FUN_1972_097b, which 1972:0f18 reaches through the object's loader hook.
void StarTrekEngine::loadR3BillboardShape(R3 *r3) {
	r3->bitmap = nullptr;

	Common::String filename;
	switch (r3->shapeId) {
	case kR3ShotTorpedo:
		filename = Common::String::format("shot%c.shp", '1' + (r3->lifetime & 1));
		break;
	case kR3ShotPhaserBeam:
		return;	// a beam has no picture; drawR3PhaserBeam draws it
	case kR3ShotPlasma:	// Romulan plasma grows on its way over
		filename = Common::String::format("plasm%c.shp", '0' + (int)(_frameIndex & 3));
		if ((_frameIndex & 3) == 0)
			r3->scale++;
		break;
	case kR3ShotHitFlash:
		filename = Common::String::format("expl0%c.shp", '0' + (r3->lifetime & 3));
		if (r3->lifetime == 5)
			_sound->playSoundEffectIndex(kSfxShieldHit);
		break;
	// The four named shapes, each one file that never changes (1972:0aa7 stores the
	// handle and nothing reloads it).
	case kR3BillboardArk7:
		filename = "ark7.shp";
		break;
	case kR3BillboardDerelict:
		filename = "derelict.shp";
		break;
	case kR3BillboardMasada:
		filename = "masada.shp";
		break;
	case kR3BillboardRepublic:
		filename = "republic.shp";
		break;
	default:
		return;
	}

	r3->bitmap = cachedR3Bitmap(filename);
}

// The shapeId == 4 arm of 1972:0b83, which formats "BigExp%02d" from DS:0x2c4a.
// The data indexes only every tenth of these (bigexp00, bigexp10 and so on) and
// Resource::loadSequentialFile walks back to the group, so all 46 frames resolve.
void StarTrekEngine::loadR3Explosion(R3 *r3) {
	int frame = CLIP<int>(r3->explosionFrame, 0, EXPLOSION_FRAMES - 1);
	r3->bitmap = cachedR3Bitmap(Common::String::format("bigexp%02d.shp", frame));
}

// Stands in for FUN_2b1e_0068, the DOS build's lookup-or-load by name (2b1e:00b9).
Bitmap *StarTrekEngine::cachedR3Bitmap(const Common::String &name) {
	if (!_r3BitmapCache.contains(name)) {
		// A missing file is remembered too, so it is not looked for again every frame.
		// FUN_2b1e_000a lays out a 256-entry cache at DS:0x8fd6 (2b1e:001b, 0x1e a slot
		// at 2b1e:002f); FUN_2b1e_0068 looks a name up and a hit costs only a lock
		// count (2b1e:025e).
		Common::MemoryReadStreamEndian *stream = _resource->loadFile(name, 0, false);
		_r3BitmapCache.setVal(name, stream != nullptr ? new Bitmap(stream) : nullptr);
	}
	return _r3BitmapCache[name];
}

// Port side: teardown for what cachedR3Bitmap and loadR3ShapeView hold.
void StarTrekEngine::freeR3Caches() {
	for (auto it = _r3ViewCache.begin(); it != _r3ViewCache.end(); ++it)
		delete it->_value.bitmap;
	_r3ViewCache.clear();
	for (auto it = _r3BitmapCache.begin(); it != _r3BitmapCache.end(); ++it)
		delete it->_value;
	_r3BitmapCache.clear();
	for (int i = 0; i < ARRAYSIZE(_planetBitmaps); i++) {
		delete _planetBitmaps[i];
		_planetBitmaps[i] = nullptr;
	}
}

// A cloak fades in over 28 steps, where the DOS build clamps it (1972:2529); the ship
// is drawn plainly until it is 20 in (1972:2536) and the last nine steps each have
// their own color map, picked by phase minus 20 (1972:2547).
#define CLOAK_MAX 28
#define CLOAK_VISIBLE 20

// Cloaking is gradual, so a ship that decloaks to fire must fade out again. The DOS
// build steps the phase inside FUN_1972_0ef7, gated on the ship at 1972:2454.
void StarTrekEngine::updateR3Cloak(R3 *r3) {
	if (r3->objectType != kR3ObjectShip || r3->cloakDevice == 0)
		return;

	int16 step = (r3->cloakActive != 0) ? 1 : -1;
	r3->cloakPhase = CLIP<int16>(r3->cloakPhase + step, 0, CLOAK_MAX);
}

// One of the nine color maps a cloaking ship is drawn through, loaded on demand.
// 1da2:0571 builds the name from DS:0x2d50 and keeps one map, keyed on DS:0x3c8.
const byte *StarTrekEngine::getR3CloakMap(int index) {
	if (_r3CloakMaps[index] == nullptr) {
		Common::MemoryReadStreamEndian *stream =
		    _resource->loadFile(Common::String::format("cloak%d.lut", index), 0, false);
		if (stream == nullptr)
			return nullptr;
		if (stream->size() < 256) {
			delete stream;
			return nullptr;
		}
		_r3CloakMaps[index] = new byte[256];
		stream->read(_r3CloakMaps[index], 256);
		delete stream;
	}
	return _r3CloakMaps[index];
}

// Remap a cloaking bitmap through the map for its step. Color zero is transparent.
// FUN_1da2_04d7, which skips runs of it (1da2:05b0).
void StarTrekEngine::applyR3Cloak(R3 *r3) {
	if (r3->bitmap == nullptr || r3->cloakDevice == 0 || r3->cloakPhase < CLOAK_VISIBLE)
		return;

	const byte *map = getR3CloakMap(r3->cloakPhase - CLOAK_VISIBLE);
	if (map == nullptr)
		return;

	// Recolouring happens in place, and the view belongs to the cache.
	if (!r3->ownsBitmap) {
		r3->bitmap = new Bitmap(*r3->bitmap);
		r3->ownsBitmap = true;
	}
	int count = r3->bitmap->width * r3->bitmap->height;
	for (int i = 0; i < count; i++) {
		byte color = r3->bitmap->pixels[i];
		if (color != 0)
			r3->bitmap->pixels[i] = map[color];
	}
}

// Port side: releases the copy applyR3Cloak took of a cached bitmap.
void StarTrekEngine::freeR3ShapeView(R3 *r3) {
	if (r3->ownsBitmap)
		delete r3->bitmap;
	r3->bitmap = nullptr;
	r3->ownsBitmap = false;
}

// Phasers are a capsule spanning 200 either side of the projectile (1972:2bc3),
// filled in beamColor + 2, cored in beamColor and outlined in beamColor + 4, in
// that order (1972:2e2d, 1972:2e3f, 1972:2e5e).
void StarTrekEngine::drawR3PhaserBeam(R3 *shot) {
	Point3 nearEnd = shot->viewPos;
	Point3 farEnd = shot->viewPos;
	for (int i = 0; i < 3; i++) {
		int32 step = shot->matrix2[2][i].multToInt(200);
		nearEnd[i] -= step;
		farEnd[i] += step;
	}
	// Both ends must be at least 50 in front of the camera (1972:2c45), the distance
	// initStarfield stores as a double (1972:00e5).
	if (nearEnd.z < 50 || farEnd.z < 50)
		return;

	// Both widths are clamped to 1 to 99 (1972:2cb3).
	int16 nearWidth = (int16)CLIP<int32>(scaleSpacePosition(shot->boundRadius >> 3, nearEnd.z), 1, 99);
	int16 farWidth = (int16)CLIP<int32>(scaleSpacePosition(shot->boundRadius >> 3, farEnd.z), 1, 99);

	int16 x1 = _starfieldCenterX + scaleSpacePosition(nearEnd.x, nearEnd.z);
	int16 y1 = _starfieldCenterY - scaleSpacePosition(nearEnd.y, nearEnd.z);
	int16 x2 = _starfieldCenterX + scaleSpacePosition(farEnd.x, farEnd.z);
	int16 y2 = _starfieldCenterY - scaleSpacePosition(farEnd.y, farEnd.z);

	// One span per row, widened by each part of the shape in turn, so the pieces
	// join up rather than overdrawing one another.
	int top = _starfieldRect.top;
	int rows = _starfieldRect.height();
	int16 *spanLeft = new int16[rows];
	int16 *spanRight = new int16[rows];
	for (int i = 0; i < rows; i++) {
		spanLeft[i] = 0x7fff;
		spanRight[i] = -0x7fff;
	}

	for (int end = 0; end < 2; end++) {
		int16 cx = end ? x2 : x1, cy = end ? y2 : y1, r = end ? farWidth : nearWidth;
		for (int dy = -r; dy <= r; dy++) {
			int row = cy + dy - top;
			if (row < 0 || row >= rows)
				continue;
			double rr = r, off = dy;
			int half = (int)sqrt(rr * rr - off * off);
			spanLeft[row] = MIN<int16>(spanLeft[row], cx - half);
			spanRight[row] = MAX<int16>(spanRight[row], cx + half);
		}
	}

	// The band joining them, its width running from one end's to the other's.
	int steps = MAX(ABS(y2 - y1), ABS(x2 - x1));
	for (int i = 0; i <= steps; i++) {
		int cx = (steps == 0) ? x1 : x1 + (x2 - x1) * i / steps;
		int cy = (steps == 0) ? y1 : y1 + (y2 - y1) * i / steps;
		int half = (steps == 0) ? nearWidth : nearWidth + (farWidth - nearWidth) * i / steps;
		int row = cy - top;
		if (row < 0 || row >= rows)
			continue;
		spanLeft[row] = MIN<int16>(spanLeft[row], cx - half);
		spanRight[row] = MAX<int16>(spanRight[row], cx + half);
	}

	byte *pixels = _gfx->getBackgroundPixels();
	byte fill = (byte)(shot->beamColor + 2);
	byte edge = (byte)(shot->beamColor + 4);

	for (int row = 0; row < rows; row++) {
		if (spanLeft[row] > spanRight[row])
			continue;
		int y = top + row;
		int left = MAX<int>(spanLeft[row], _starfieldRect.left);
		int right = MIN<int>(spanRight[row], _starfieldRect.right - 1);
		for (int x = left; x <= right; x++)
			pixels[y * SCREEN_WIDTH + x] =
			    (x == spanLeft[row] || x == spanRight[row]) ? edge : fill;
	}

	delete[] spanLeft;
	delete[] spanRight;

	int coreSteps = MAX(ABS(y2 - y1), ABS(x2 - x1));
	for (int i = 0; i <= coreSteps; i++) {
		int x = (coreSteps == 0) ? x1 : x1 + (x2 - x1) * i / coreSteps;
		int y = (coreSteps == 0) ? y1 : y1 + (y2 - y1) * i / coreSteps;
		if (_starfieldRect.contains(x, y))
			pixels[y * SCREEN_WIDTH + x] = (byte)shot->beamColor;
	}
}

// The colour our own ship is drawn in at the middle of the scope. The DOS build
// writes it straight into the bitmap at 0x90, the centre of a 17 by 17 patch
// (11dc:0d3b).
#define SCOPE_OWN_COLOR 0x8b

// One colour per contact, in the order the ships were spawned rather than by class.
// The DOS build keeps them as bytes at DS:0x014a and indexes them by the same loop
// counter, taken modulo four (11dc:0e8e).
static const byte scopeContactColors[] = { 0x2e, 0x78, 0x64, 0x56 };

// FUN_11dc_0c77, which allocates the patch on first use (11dc:0ca8).
void StarTrekEngine::drawTacticalScope() {
	if (_tacticalScopeSprite.bitmap == nullptr)
		return;

	byte *pixels = _tacticalScopeSprite.bitmap->pixels;
	memset(pixels, 0, SCOPE_SIZE * SCOPE_SIZE);
	pixels[(SCOPE_SIZE / 2) * SCOPE_SIZE + SCOPE_SIZE / 2] = SCOPE_OWN_COLOR;

	for (int i = 0; i < _bridgeShipCount && i < ARRAYSIZE(scopeContactColors); i++) {
		R3 *ship = &_bridgeShipR3[i];
		if (ship->objectType != kR3ObjectShip)
			continue;
		// The cloak counts up as it engages, so a contact drops off the scope once
		// its cloak has bitten rather than when it is nearly down.
		if (ship->cloakActive != 0 && ship->cloakPhase >= CLOAK_VISIBLE)
			continue;
		if (ship->viewDistance < _flt_50898)	// the same near plane the starfield uses
			continue;

		int32 bearing = r3Atan2(ship->viewPos.y, ship->viewPos.x);
		double flatX = ship->viewPos.x, flatY = ship->viewPos.y;
		int32 flat = (int32)sqrt(flatX * flatX + flatY * flatY);
		int32 elevation = r3Atan2(ship->viewPos.z, flat);

		// Dead ahead plots at the center and astern at the rim: the DOS build halves
		// the elevation and takes its sine (11dc:0e1c, 11dc:0e27, 2407:0206).
		int radius = (int)(SCOPE_RADIUS * sin(r3Radians((256 - elevation) >> 1)));
		// Floored, as the fixed-point products are, and halved on the way in
		// (11dc:0e5e) so the plot fits the patch.
		int dx = (int)floor(radius * cos(r3Radians(bearing)));	// 2407:02d2
		int dyDown = (int)floor(-radius * sin(r3Radians(bearing)));
		int col = SCOPE_SIZE / 2 + (dx + 1) / 2;
		int row = SCOPE_SIZE / 2 + (dyDown + 1) / 2;

		if (col >= 0 && col < SCOPE_SIZE && row >= 0 && row < SCOPE_SIZE)
			pixels[row * SCOPE_SIZE + col] = scopeContactColors[i];
	}

	_tacticalScopeSprite.bitmapChanged = true;
}

void StarTrekEngine::drawR3Shape(R3 *r3) {
	if (r3->objectType != kR3ObjectPlanet && r3->objectType != kR3ObjectShip
	        && r3->objectType != kR3ObjectBillboard && r3->objectType != kR3ObjectExplosion)
		return;

	// A ship loads the view matching its orientation. Objects given a bitmap by their
	// owner, such as the intro's planet and credits, keep it.
	bool loadedHere = true;
	if (r3->objectType == kR3ObjectShip) {
		loadR3ShapeView(r3);
		applyR3Cloak(r3);
	} else if (r3->objectType == kR3ObjectPlanet) {
		renderR3Planet(r3);
	} else if (r3->objectType == kR3ObjectExplosion) {
		loadR3Explosion(r3);
	} else if (r3->bitmap == nullptr) {
		loadR3BillboardShape(r3);
	} else {
		loadedHere = false;
	}

	if (r3->bitmap != nullptr) {
		// Two 2x2 mappings between the bitmap's own axes (u, v) and the
		// screen, each the inverse of the other with the apparent size
		// folded in.
		double sizeRatio = ((double)r3->scale * _starfieldCameraDistance) / r3->viewPos.z;
		double invSizeRatio = 1.0 / sizeRatio;

		double xFromU = 1.0;
		double yFromU = 0.0;
		double xFromV = 0.0;
		double yFromV = 1.0;
		double uFromX = 1.0;
		double vFromX = 0.0;
		double uFromY = 0.0;
		double vFromY = 0.0;

		switch (r3->objectType) {
		case kR3ObjectShip: {
			// Pre-rendered views need turning to match the ship's orientation: pair the
			// view's axes whose projection is least edge-on and build the mapping from those.
			const Matrix &view = r3->viewMatrix;
			const Matrix &ship = r3->matrix2;

			double minorXY = view[0][0].toDouble() * view[1][1].toDouble()
			               - view[1][0].toDouble() * view[0][1].toDouble();
			double minorYZ = view[1][0].toDouble() * view[2][1].toDouble()
			               - view[2][0].toDouble() * view[1][1].toDouble();
			double minorXZ = view[0][0].toDouble() * view[2][1].toDouble()
			               - view[2][0].toDouble() * view[0][1].toDouble();

			// The three are compared at fixed weights, each divided after an abs:
			// four, two and one (1972:124f, 1972:1270, 1972:1291). X and Z is the
			// pair unless one of the others wins (1972:129b).
			int axisA = 0, axisB = 2;
			double weightedXY = ABS(minorXY) / 4.0;
			double weightedYZ = ABS(minorYZ) / 2.0;
			double weightedXZ = ABS(minorXZ);
			if (weightedYZ < weightedXY) {
				if (weightedXZ < weightedXY)
					axisB = 1;
			} else if (weightedXZ < weightedYZ) {
				axisA = 1;
			}

			// Two rows of three, one from each of the view's first two columns.
			double rowA[3], rowB[3];
			for (int col = 0; col < 3; col++) {
				rowA[col] = view[axisB][1].toDouble() * ship[axisA][col].toDouble()
				          - view[axisA][1].toDouble() * ship[axisB][col].toDouble();
				rowB[col] = view[axisB][0].toDouble() * ship[axisA][col].toDouble()
				          - view[axisA][0].toDouble() * ship[axisB][col].toDouble();
			}

			// Divide through by depth to get the flat mapping onto the screen.
			double ratioX = (double)r3->viewPos.x / r3->viewPos.z;
			double ratioY = (double)r3->viewPos.y / r3->viewPos.z;
			// The DOS build builds the second row the other way round and negates
			// one term of each row (1972:1439, 1972:17a5, 1972:17b2).
			xFromU = rowA[0] - rowA[2] * ratioX;
			yFromU = -(rowA[1] - rowA[2] * ratioY);
			xFromV = rowB[0] - rowB[2] * ratioX;
			yFromV = -(rowB[1] - rowB[2] * ratioY);

			double minor = view[axisA][0].toDouble() * view[axisB][1].toDouble()
			             - view[axisB][0].toDouble() * view[axisA][1].toDouble();
			if (minor != 0.0)
				sizeRatio /= minor;

			if (r3->mirrored) {
				xFromU = -xFromU;
				yFromU = -yFromU;
			}

			double determinant = xFromU * yFromV - yFromU * xFromV;
			if (determinant == 0.0 || sizeRatio == 0.0)
				determinant = sizeRatio = 1.0;
			// The forward mapping is scaled below, so the reverse has to undo that too.
			invSizeRatio = 1.0 / (sizeRatio * determinant);

			uFromX = yFromV;
			vFromX = -yFromU;
			uFromY = -xFromV;
			vFromY = xFromU;

			xFromU *= sizeRatio;
			yFromU *= sizeRatio;
			xFromV *= sizeRatio;
			yFromV *= sizeRatio;
			uFromX *= invSizeRatio;
			vFromX *= invSizeRatio;
			uFromY *= invSizeRatio;
			vFromY *= invSizeRatio;
			break;
		}
		case kR3ObjectExplosion:
			// An explosion, scaled like a planet (the DOS build sends type 4 to the
			// type-1 arm, 1972:0ef7).
		case kR3ObjectPlanet:
			// A planet. Its image is rebuilt every frame for the direction it is seen
			// from, so it only needs scaling here, within limits.
			sizeRatio = CLIP(sizeRatio, 0.01, 10.0);	// 1972:10ea
			invSizeRatio = 1.0 / sizeRatio;
			// fall through
		case kR3ObjectBillboard:
			xFromU = sizeRatio;
			yFromU = 0.0;
			xFromV = 0.0;
			yFromV = sizeRatio;
			uFromX = invSizeRatio;
			vFromX = 0.0;
			uFromY = 0.0;
			vFromY = invSizeRatio;
			break;
		default:
			break;
		}

		r3->field80 = uFromX;
		r3->field88 = vFromX;
		r3->field90 = uFromY;
		r3->field98 = vFromY;

		// xFromU, (bitmap->xoffset + 2), r3->screenX,
		double tmp = r3->screenX - ((double)r3->bitmap->xoffset + 2) * xFromU;
		// xFromV, (bitmap->yoffset + 2), tmp
		double xOrigin = tmp - ((double)r3->bitmap->yoffset + 2) * xFromV;

		// yFromU, (bitmap->xoffset + 2), r3->screenY
		tmp = r3->screenY - ((double)r3->bitmap->xoffset + 2) * yFromU;
		// yFromV, (bitmap->yoffset + 2), tmp
		double yOrigin = tmp - ((double)r3->bitmap->yoffset + 2) * yFromV;

		// uFromX, r3->screenX, bitmap->xoffset + 2
		tmp = ((double)r3->bitmap->xoffset + 2) - uFromX * r3->screenX;
		double uOrigin = tmp - uFromY * r3->screenY;

		tmp = ((double)r3->bitmap->yoffset + 2) - vFromX * r3->screenX;
		double vOrigin = tmp - vFromY * r3->screenY;

		double dbl3e4 = (double)r3->bitmap->width + 2;
		double dbl3ec = (double)r3->bitmap->height + 2;

		double thing[8];
		tmp = 1.0 * xFromU;
		thing[0] = 1.0 * xFromV + tmp + xOrigin;

		tmp = 1.0 * yFromU;
		thing[1] = 1.0 * yFromV + tmp + yOrigin;

		tmp = 1.0 * xFromU;
		thing[2] = dbl3ec * xFromV + tmp + xOrigin;

		tmp = 1.0 * yFromU;
		thing[3] = dbl3ec * yFromV + tmp + yOrigin;

		thing[4] = dbl3ec * xFromV + dbl3e4 * xFromU + xOrigin;
		thing[5] = dbl3ec * yFromV + dbl3e4 * yFromU + yOrigin;

		thing[6] = 1.0 * xFromV + dbl3e4 * xFromU + xOrigin;
		thing[7] = 1.0 * yFromV + dbl3e4 * yFromU + yOrigin;

		int16 *rightBounds = new int16[SCREEN_HEIGHT];
		int16 *leftBounds = new int16[SCREEN_HEIGHT];

		for (int y = _starfieldRect.top; y < _starfieldRect.bottom; y++) {
			leftBounds[y] = _starfieldRect.right;
			rightBounds[y] = _starfieldRect.left - 1;
		}

		int16 shpImageTop = _starfieldRect.bottom - 1;
		int16 shpImageBottom = _starfieldRect.top;

		for (int i = 0; i < 4; i++) {
			int16 index1 = i;
			int16 index2 = (i + 1) & 3;

			if (thing[index1 * 2 + 1] > thing[index2 * 2 + 1]) {
				index1 = index2;
				index2 = i;
			}

			int16 top = ceil(thing[index1 * 2 + 1]);
			int16 bottom = floor(thing[index2 * 2 + 1]);

			if (top > bottom)
				continue;
			if (top > _starfieldRect.bottom - 1)
				continue;
			if (bottom < _starfieldRect.top)
				continue;
			if (top < _starfieldRect.top)
				top = _starfieldRect.top;
			if (bottom > _starfieldRect.bottom - 1)
				bottom = _starfieldRect.bottom - 1;

			if (top < shpImageTop)
				shpImageTop = top;
			if (bottom > shpImageBottom)
				shpImageBottom = bottom;

			double dbl3f4;
			if (thing[index2 * 2 + 1] == thing[index1 * 2 + 1])
				dbl3f4 = 0.0;
			else
				dbl3f4 = (thing[index2 * 2] - thing[index1 * 2]) / (thing[index2 * 2 + 1] - thing[index1 * 2 + 1]);

			int32 boundDiff = (int32)(0x10000 * dbl3f4); // var3ec
			int32 boundBase = (int32)(((top - thing[index1 * 2 + 1]) * dbl3f4 + thing[index1 * 2]) * 0x10000); // var3e8

			for (int y = top; y <= bottom; y++) {
				int16 rightBound = boundBase >> 16;
				int16 leftBound = (boundBase + 0xffff) >> 16;

				if (leftBound < _starfieldRect.left)
					leftBound = _starfieldRect.left;
				if (leftBound < leftBounds[y])
					leftBounds[y] = leftBound;

				if (rightBound > _starfieldRect.right - 1)
					rightBound = _starfieldRect.right - 1;
				if (rightBound > rightBounds[y])
					rightBounds[y] = rightBound;

				boundBase += boundDiff;
			}
		}

		while (shpImageTop <= shpImageBottom) {
			if (leftBounds[shpImageTop] > rightBounds[shpImageTop])
				shpImageTop++;
			else
				break;
		}
		while (shpImageTop <= shpImageBottom) {
			if (leftBounds[shpImageBottom] > rightBounds[shpImageBottom])
				shpImageBottom--;
			else
				break;
		}

		if (shpImageTop <= shpImageBottom) {
			bool lowDetail = false;
			if (r3->objectType == kR3ObjectShip) {
				// Ships switch to the low-detail path later than other objects.
				lowDetail = (((r3->scale * _starfieldCameraDistance) << 1) / 5 <= r3->viewPos.z);
			} else
				lowDetail = (((r3->scale * _starfieldCameraDistance) << 1) / 3 <= r3->viewPos.z);

			// The offset phase is fixed per object so the pattern does not crawl each frame.
			uint16 ditherSeed = 0;
			if (!lowDetail) {
				if (r3->objectType == kR3ObjectBillboard) {
					ditherSeed = (_frameIndex << 3) ^ _frameIndex;
				} else if (r3->objectType == kR3ObjectPlanet) {
					// A planet carries no view matrix, so its surface identity stands in.
					ditherSeed = (uint16)((r3->planetSeed << 3) ^ r3->planetClass);
				} else {
					int16 sum = 0;
					for (int row = 0; row < 3; row++)
						for (int col = 0; col < 3; col++)
							sum += r3->viewMatrix[row][col].raw();
					ditherSeed = (uint16)(((sum >> 3) + (sum >> 6)) ^ sum);
				}
			}

			// Amount added to X/Y positions after each pixel is drawn
			int16 xDiff = (int16)(uFromX * 256);
			int16 yDiff = (int16)(vFromX * 256);

			int16 uStepY = (int16)(uFromY * 256);
			int16 vStepY = (int16)(vFromY * 256);

			int16 uAtRow = uStepY * shpImageTop + (int16)(uOrigin * 256);
			int16 vAtRow = vStepY * shpImageTop + (int16)(vOrigin * 256);

			// Only the shape and the two pixel guard band around it are written, and
			// only those are ever sampled, so the rest is left holding the previous
			// object. 252f:02f2 allocates the 64008-byte surface at startup and holds
			// it at DS:0xd498.
			if (_r3ScratchBitmap == nullptr)
				_r3ScratchBitmap = new Bitmap(256, 249);	// 1972:231a, 1972:2324
			Bitmap &tmpBitmap = *_r3ScratchBitmap;

			int16 bitmapWidth = r3->bitmap->width;
			int16 bitmapHeight = r3->bitmap->height;

			if (bitmapHeight > 245)
				error("Shape height too big in drawR3Shape!");
			if (bitmapWidth > 252)
				error("Shape width too big in drawR3Shape!");

			for (int i = 0; i < 2; i++)
				memset(tmpBitmap.pixels + i * 256, 0, bitmapWidth + 4);
			for (int i = 0; i < 2; i++)
				memset(tmpBitmap.pixels + (bitmapHeight + 2 + i) * 256, 0, bitmapWidth + 4);

			for (int i = 0; i < bitmapHeight; i++) {
				tmpBitmap.pixels[512 + i * 256 + 0] = 0;
				tmpBitmap.pixels[512 + i * 256 + 1] = 0;
				tmpBitmap.pixels[512 + i * 256 + bitmapWidth + 2] = 0;
				tmpBitmap.pixels[512 + i * 256 + bitmapWidth + 3] = 0;
			}

			_gfx->copyRectBetweenBitmaps(&tmpBitmap, 2, 2, r3->bitmap, 0, 0, bitmapWidth, bitmapHeight);

			byte *bgPixels = _gfx->getBackgroundPixels() + shpImageTop * SCREEN_WIDTH;

			for (int y = shpImageTop; y <= shpImageBottom; y++) {
				int16 leftBound = leftBounds[y];
				int16 rowWidth = rightBounds[y] - leftBound;

				int16 srcX = leftBound * xDiff + uAtRow;
				int16 srcY = leftBound * yDiff + vAtRow;
				uAtRow += uStepY;
				vAtRow += vStepY;

				byte *bgPixels2 = bgPixels + leftBound;
				bgPixels += SCREEN_WIDTH;

				if (rowWidth == 0)
					continue;

				if (lowDetail) {
					srcX += 0x80;
					srcY += 0x80;

					int16 cx = srcX;
					int16 bx = srcY;
					byte *di = bgPixels2;

					for (int a = 0; a < rowWidth; a++) {
						byte b = tmpBitmap.pixels[(bx & 0xff00) + (cx >> 8)];
						cx += xDiff;
						bx += yDiff;
						if (b == 0)
							di++;
						else
							*(di++) = b;
					}
				} else {
					// Magnified: nudge each sample by a sub-pixel offset to break up the blocks.
					int16 cx = srcX;
					int16 bx = srcY;
					byte *di = bgPixels2;
					int phase = (ditherSeed + leftBound + y) & 7;

					int16 nudgeBase = r3DitherOffsets[phase];
					for (int a = 0; a < rowWidth; a++) {
						int16 nudge = r3DitherOffsets[(phase + a) & 7] - nudgeBase;
						byte b = tmpBitmap.pixels[((bx + nudge) & 0xff00) + ((cx + nudge) >> 8)];
						cx += xDiff;
						bx += yDiff;
						if (b == 0)
							di++;
						else
							*(di++) = b;
					}
				}
			}
		}

		delete[] rightBounds;
		delete[] leftBounds;
	}

	if (loadedHere)
		freeR3ShapeView(r3);
}

// Anything nearer than 50 is at or behind the camera: 1972:00e5 puts the 50 in
// DS:0xae48, 1972:2924 loads it and 1972:2930 rejects. Beyond that the object is
// treated as a sphere of radius boundRadius and tested against the four edge planes
// of the view: the signs of x and y pick one horizontal and one vertical plane
// (1972:293b, 1972:29e5) and each plane value is sign-checked (1972:2a8f, 1972:2aa6).
bool StarTrekEngine::isR3InView(R3 *r3) {
	int32 x = r3->viewPos.x;
	int32 y = r3->viewPos.y;
	int32 z = r3->viewPos.z;
	int32 radius = r3->boundRadius;
	int32 divisor = _starfieldCameraDistance;

	if (z < _flt_50898)	// the near plane the starfield already culls against
		return false;

	int64 horizontal;
	if (x <= 0)
		horizontal = (int64)divisor * (x + radius) + (int64)_starfieldHalfWidth * z;
	else
		horizontal = (int64)_starfieldHalfWidth * z - (int64)divisor * (x - radius);

	int64 vertical;
	if (y <= 0)
		vertical = (int64)divisor * (y + radius) + (int64)_starfieldHalfHeight * z;
	else
		vertical = (int64)_starfieldHalfHeight * z - (int64)divisor * (y - radius);

	return horizontal > 0 && vertical > 0;
}

Point3 StarTrekEngine::constructPoint3ForStarfield(int16 x, int16 y, int16 z) {
	Point3 point;
	point.z = z;
	point.y = y * z / _starfieldCameraDistance;
	point.x = x * z / _starfieldCameraDistance;

	return point;
}

Point3 StarTrekEngine::matrixMult(const Matrix &weight, const Point3 &point) {
	Point3 p;
	for (int i = 0; i < 3; i++) {
		p[i] = 0;
		for (int j = 0; j < 3; j++)
			p[i] += (int16)weight[i][j].multToInt(point[j]);
	}
	return p;
}

Point3 StarTrekEngine::matrixMult(const Point3 &point, const Matrix &weight) {
	Point3 p = Point3();
	for (int i = 0; i < 3; i++) {
		p[i] = 0;
		for (int j = 0; j < 3; j++)
			p[i] += (int16)weight[j][i].multToInt(point[j]);
	}
	return p;
}

int32 StarTrekEngine::scaleSpacePosition(int32 x, int32 z) {
	if (x == 0 || z == 0)
		return 0;
	return (x * _starfieldCameraDistance) / z;
}

Matrix StarTrekEngine::initMatrix() {
	Matrix mat;
	mat[0][0] = 1.0;
	mat[1][1] = 1.0;
	mat[2][2] = 1.0;
	return mat;
}

Matrix StarTrekEngine::initSpeedMatrixForXZMovement(Angle angle, const Matrix &matrix) {
	Fixed14 sinVal = sin(angle.toDouble());
	Fixed14 cosVal = cos(angle.toDouble());

	Matrix matrix1 = initMatrix();
	matrix1[0].x = cosVal;
	matrix1[0].z = -sinVal;
	matrix1[2].x = sinVal;
	matrix1[2].z = cosVal;

	return matrix * matrix1;
}

// A turn about the X axis, FUN_2407_096c to the above's FUN_2407_09f4.
Matrix StarTrekEngine::initPitchMatrix(Angle angle, const Matrix &matrix) {
	Fixed14 sinVal = sin(angle.toDouble());
	Fixed14 cosVal = cos(angle.toDouble());

	Matrix matrix1 = initMatrix();
	matrix1[1].y = cosVal;
	matrix1[1].z = sinVal;
	matrix1[2].y = -sinVal;
	matrix1[2].z = cosVal;

	return matrix * matrix1;
}


// Space combat, ported from segment 2f0d. Projectiles are billboard R3 objects from
// the same pool as everything else.

// Ship performance values, indexed by their offset in the DOS build's structure.
static int32 r3ShipParam32(const R3 *ship, int offset) {
	int i = (offset - 0x100) / 2;
	uint32 low = (uint16)ship->shipParams[i];
	uint32 high = (uint16)ship->shipParams[i + 1];
	return (int32)(low | (high << 16));
}

static void r3SetShipParam32(R3 *ship, int offset, int32 value) {
	int i = (offset - 0x100) / 2;
	ship->shipParams[i] = (int16)(value & 0xffff);
	ship->shipParams[i + 1] = (int16)((value >> 16) & 0xffff);
}

// Power drawn per frame by each subsystem a ship can switch on: shields ten
// (2f0d:1101), a cloak twenty (2f0d:1173), weapons ten (2f0d:11cc), and 0x46 buys
// full thrust (2f0d:1231).
#define SHIELD_POWER 10
#define WEAPON_POWER 10
#define CLOAK_POWER 20
#define FULL_THRUST_POWER 0x46

// Power comes from the impulse engines and both warp nacelles (2f0d:10a6).
// Unaffordable requests are dropped and the remainder becomes thrust.
void StarTrekEngine::updateR3Power(R3 *ship) {
	ship->power = ship->systems[kR3SystemImpulseEngines].charge
	            + ship->systems[kR3SystemPortWarpEngine].charge
	            + ship->systems[kR3SystemStarboardWarpEngine].charge;

	// Scott's reserve tops up the engines' own output, and only ours: 2f0d:10bf
	// compares the ship it was handed against the Enterprise before spending it.
	if (ship == &_enterpriseR3 && _emergencyPower.framesLeft != 0) {
		ship->power += _emergencyPower.perFrame;
		_emergencyPower.framesLeft--;
	}

	if (ship->shieldsRequested == 0) {
		ship->shieldsUp = 0;
	} else if (ship->power < SHIELD_POWER) {
		if (ship->shieldsUp != 0) {
			if (ship == &_enterpriseR3)
				queueBridgeEvent(kBridgeEventShieldsFailing);
			ship->shieldsUp = 0;
		}
	} else {
		ship->power -= SHIELD_POWER;
		ship->shieldsUp = 1;
	}

	if (ship->cloakRequested == 0 || ship->power < CLOAK_POWER) {
		ship->cloakActive = 0;
	} else {
		if (ship->cloakActive == 0)
			ship->cloakPhase = 0;
		ship->power -= CLOAK_POWER;
		ship->cloakActive = 1;
	}

	if (ship->weaponsRequested == 0) {
		ship->weaponsArmed = 0;
	} else if (ship->power < WEAPON_POWER) {
		if (ship->weaponsArmed != 0) {
			if (ship == &_enterpriseR3)
				queueBridgeEvent(kBridgeEventWeaponsOffline);
			ship->weaponsArmed = 0;
		}
	} else {
		ship->power -= WEAPON_POWER;
		ship->weaponsArmed = 1;
	}

	// Whatever remains goes to the engines; a full 0x46 buys top thrust, and less buys
	// proportionally less. FUN_2f0d_109d takes the cost signed, so backing up refunds
	// power (2f0d:12dc).
	int32 maxThrust = r3ShipParam32(ship, kR3ParamMaxThrust);
	int32 wantThrust = r3ShipParam32(ship, kR3ParamWantThrust);
	int16 spare = MIN<int16>(ship->power, FULL_THRUST_POWER);

	int32 needed = maxThrust ? (int32)(((int64)wantThrust * FULL_THRUST_POWER) / maxThrust) : 0;
	if (spare < needed) {
		ship->thrust = (int32)(((int64)maxThrust * spare) / FULL_THRUST_POWER);
		ship->power -= spare;
	} else {
		ship->thrust = wantThrust;
		ship->power -= (int16)needed;
	}
}

// FUN_2f0d_195d. Shields and systems regain a point every 32 frames. The Enterprise's
// assigned system gains a second in the same tick, and the assignment clears when whole.
void StarTrekEngine::updateR3Repairs(R3 *ship) {
	// Every 32nd tick, on the 7th (2f0d:196a).
	if ((_frameIndex & 0x1f) != 7)
		return;

	for (int i = 0; i < NUM_R3_SIDES; i++)
		ship->shields[i].charge = MIN<int16>(ship->shields[i].charge + 1, ship->shields[i].maxCharge);
	for (int i = 0; i < kR3NumSystems; i++)
		ship->systems[i].charge = MIN<int16>(ship->systems[i].charge + 1, ship->systems[i].maxCharge);

	if (ship != &_enterpriseR3 || _bridgeRepairTarget == kR3RepairNone)
		return;

	// A repair order covers a run of neighboring parts: both torpedo banks
	// together, both phaser banks, all three engines, or every shield facing.
	R3System *parts;
	int count;
	if (_bridgeRepairTarget == kR3RepairShields) {
		parts = ship->shields;
		count = NUM_R3_SIDES;
	} else {
		parts = &ship->systems[_bridgeRepairTarget];
		switch (_bridgeRepairTarget) {
		case kR3SystemPortTorpedoes:
		case kR3SystemPortPhasers:
			count = 2;
			break;
		case kR3SystemImpulseEngines:
			count = 3;
			break;
		default:
			count = 1;
			break;
		}
	}

	int stillBroken = 0;
	for (int i = 0; i < count; i++) {
		if (parts[i].charge < parts[i].maxCharge)
			parts[i].charge = MIN<int16>(parts[i].charge + 1, parts[i].maxCharge);
		// Counted after the repair, so the part finished on this tick is not still
		// broken and the order clears the moment the work is done.
		if (parts[i].charge < parts[i].maxCharge)
			stillBroken++;
	}

	if (stillBroken == 0) {
		queueBridgeEvent(kBridgeEventRepaired, _bridgeRepairTarget);
		_bridgeRepairTarget = kR3RepairNone;
	}
}

// Step one axis towards its command by at most maxStep, scaled by bridge damage.
static void slewR3Rate(int32 *rate, int32 command, int32 maxRate, int32 maxStep, int32 handling) {
	int32 delta = command - *rate;
	if (delta == 0)
		return;

	delta = CLIP<int32>(delta, -maxStep, maxStep);
	*rate += (int32)(((int64)delta * handling) >> 14);
	*rate = CLIP<int32>(*rate, -maxRate, maxRate);
}

// `a` and `b` name the two rows that swing; the third is the one turned about. The rows
// are held within a unit: the DOS build's fixed-point products cannot exceed
// one, and Fixed14 will not hold more.
static void rotateR3About(Matrix &m, int a, int b, double radians) {
	double c = cos(radians), s = sin(radians);
	for (int i = 0; i < 3; i++) {
		double va = m[a][i].toDouble(), vb = m[b][i].toDouble();
		m[a][i] = Fixed14(CLIP(c * va + s * vb, -1.0, 1.0));
		m[b][i] = Fixed14(CLIP(c * vb - s * va, -1.0, 1.0));
	}
}

// FUN_2f0d_1bd5 steps the control rates, rotates by them, then sets velocity along the
// new heading.
void StarTrekEngine::steerR3Ship(R3 *ship) {
	int32 handling = 0x4000;	// Fixed14 one: undamaged
	const R3System &bridge = ship->systems[kR3SystemBridge];
	if (bridge.maxCharge > 0)
		handling = fixed14Ratio(bridge.charge, bridge.maxCharge);

	int32 maxRate = r3ShipParam32(ship, kR3ParamMaxTurnRate);
	int32 maxStep = r3ShipParam32(ship, kR3ParamTurnStep);

	slewR3Rate(&ship->pitchRate, ship->pitchCommand, maxRate, maxStep, handling);
	slewR3Rate(&ship->yawRate, ship->yawCommand, maxRate, maxStep, handling);
	slewR3Rate(&ship->rollRate, ship->rollCommand, maxRate, maxStep, handling);

	// The rates are in 1/1024 radian a frame (2407:013d, 2407:0144), the unit of the
	// DOS build's tables.
	double yaw = (double)(ship->yawRate >> 16) / RATE_UNITS_PER_RADIAN;
	double pitch = (double)(ship->pitchRate >> 16) / RATE_UNITS_PER_RADIAN;
	double roll = (double)(ship->rollRate >> 16) / RATE_UNITS_PER_RADIAN;
	if (pitch != 0.0)
		rotateR3About(ship->matrix, 1, 2, pitch);
	if (yaw != 0.0)
		rotateR3About(ship->matrix, 2, 0, yaw);
	if (roll != 0.0)
		rotateR3About(ship->matrix, 0, 1, roll);

	// Accumulate the rotation on each axis, in 1024ths of a turn (2407:01b9). This
	// counts distance turned rather than net direction, so a maneuver that turns
	// back still completes.
	ship->accumPitch += (int32)(ABS(ship->pitchRate) / (2.0 * M_PI));
	ship->accumYaw += (int32)(ABS(ship->yawRate) / (2.0 * M_PI));
	ship->accumRoll += (int32)(ABS(ship->rollRate) / (2.0 * M_PI));
	if (ship->maneuverTimer > 0)
		ship->maneuverTimer--;

	setR3Velocity(ship, ship->thrust);
}

// The cursor's offset from the viewscreen's center is the helm order; FUN_11dc_042c
// does it inline in its mouse-motion arm.
void StarTrekEngine::steerEnterpriseToCursor(int16 mouseX, int16 mouseY) {
	int16 halfW = MAX<int16>(1, _starfieldRect.width() / 2);
	int16 halfH = MAX<int16>(1, _starfieldRect.height() / 2);
	int16 centerX = _starfieldRect.left + halfW;
	int16 centerY = _starfieldRect.top + halfH;

	// Right of center asks for starboard, below center for the nose down, a unit of
	// command a pixel and unclamped (11dc:0601); the rate limit does the rest.
	_enterpriseR3.yawCommand = (int32)(mouseX - centerX) << 16;
	_enterpriseR3.pitchCommand = (int32)(mouseY - centerY) << 16;
}

// Stopped to full in ninths from the number row (11dc:185c), or backing at an
// eighth (11dc:1832).
// Not in orbit (11dc:185c).
void StarTrekEngine::setEnterpriseThrottle(int ninths) {
	if (_enterpriseState.inOrbit)
		return;
	int32 maxThrust = r3ShipParam32(&_enterpriseR3, kR3ParamMaxThrust);
	// 11dc:1843 negates the maximum and 11dc:184d shifts it right by three, which
	// rounds away from zero where a C divide would not.
	int32 thrust = (ninths < 0) ? -((maxThrust + 7) / 8) : maxThrust * CLIP(ninths, 0, 9) / 9;
	r3SetShipParam32(&_enterpriseR3, kR3ParamWantThrust, thrust);
}

// A shot leaves the ship under way at a quarter of its thrust. Returns the
// distance a frame that throttle covers, for the shot to move it by meanwhile.
// FUN_11dc_3b21 does both inline, at 11dc:3bf5 and 11dc:3bd9.
int32 StarTrekEngine::setEnterpriseCruiseThrottle() {
	int32 maxThrust = r3ShipParam32(&_enterpriseR3, kR3ParamMaxThrust);
	r3SetShipParam32(&_enterpriseR3, kR3ParamWantThrust, maxThrust >> 2);
	// Thrust is 16.16, so a quarter of it in whole units is a shift of 16 plus 2.
	return maxThrust >> 18;
}

// FUN_346c_091c.
void StarTrekEngine::resetR3FlightControls(R3 *ship) {
	ship->pitchCommand = ship->yawCommand = ship->rollCommand = 0;
	ship->pitchRate = ship->yawRate = ship->rollRate = 0;
	ship->speedScalar = 0;
	r3SetShipParam32(ship, kR3ParamWantThrust, 0);
}

// The order follows the key while it is held.
// Not in orbit (11dc:0588).
void StarTrekEngine::rollEnterprise(int direction) {
	if (_enterpriseState.inOrbit)
		return;
	int32 maxRate = r3ShipParam32(&_enterpriseR3, kR3ParamMaxTurnRate);
	_enterpriseR3.rollCommand = maxRate * CLIP(direction, -1, 1);
}

// A maneuver step that leaves the throttle alone returns this. It cannot be -1:
// thrust is signed now that ships back off, so -1 is a value a step could mean.
#define THRUST_UNCHANGED INT32_MIN


// Whether a ship is running one of the maneuvers, held in R3::attackState.
enum R3AttackState {
	kR3AttackIdle = 0,
	kR3AttackManeuvering = 1
};

// True once the range is opening and the target is beyond the preferred distance.
static bool r3ShouldBreakOff(R3 *ship) {
	return ship->closingRate > 0 && ship->range > ship->preferredRange;
}

// Steps of maneuver 1, held in R3::maneuverSubState.
enum R3LoopStep {
	kR3LoopCommit = 0,
	kR3LoopTurning = 1
};

// Maneuver 1: pitch hard and hold. Breaks off after half a turn if the range has
// opened, otherwise after a full circle. FUN_2f0d_2781 is the first of the three
// arms the table at DS:0x1060 selects between (2f0d:0817).
static int32 r3ManeuverLoop(R3 *ship, uint16 random, int32 maxTurnRate, int32 maxThrust) {
	int32 thrust = THRUST_UNCHANGED;
	switch (ship->maneuverSubState) {
	case kR3LoopCommit:
		thrust = maxThrust;	// 2f0d:279f
		// Either way round, on the low bit of the roll (2f0d:27ac, 2f0d:27d6).
		ship->pitchCommand = (random & 1) ? -maxTurnRate : maxTurnRate;
		ship->yawCommand = 0;
		ship->rollCommand = 0;
		ship->accumPitch = 0;	// 2f0d:27ff
		ship->maneuverSubState++;
		break;
	case kR3LoopTurning:
		if ((ship->accumPitch >> 16) >= HALF_TURN) {	// 2f0d:2819
			if (ship->closingRate > 0)	// 2f0d:2836
				ship->attackState = kR3AttackIdle;	// 2f0d:2852
			ship->maneuverSubState++;
		}
		break;
	default:
		if ((ship->accumPitch >> 16) >= FULL_TURN)	// 2f0d:2869
			ship->attackState = kR3AttackIdle;
		break;
	}

	return thrust;
}

// Steps of maneuver 2, held in R3::maneuverSubState.
enum R3ReverseStep {
	kR3ReverseStart = 0,
	kR3ReversePauseBeforePitch = 1,
	kR3ReversePitching = 2,
	kR3ReversePauseBeforeYaw = 3,
	kR3ReverseYawing = 4,
	kR3ReversePauseBeforePitch2 = 5,
	kR3ReversePitching2 = 6,
	kR3ReversePauseBeforePitch3 = 7
};

// Maneuver 2: pitch up a quarter turn, yaw a half either way (2f0d:29b7), pitch up
// a quarter, pausing between; the pitch commands are negative (2f0d:293e).
// FUN_2f0d_28bf runs nine sub-states, and the eighth (2f0d:2acc)
// issues a fourth pitch that the ninth abandons a tick later; that is kept.
static int32 r3ManeuverReverse(R3 *ship, uint16 random, int32 maxTurnRate, int32 maxThrust) {
	int32 thrust = THRUST_UNCHANGED;
	switch (ship->maneuverSubState) {
	case kR3ReverseStart:
		thrust = maxThrust;
		ship->pitchCommand = 0;
		ship->yawCommand = 0;
		ship->rollCommand = 0;
		ship->maneuverTimer = 32;	// 2f0d:2915
		ship->maneuverSubState++;
		break;
	case kR3ReversePauseBeforePitch:
	case kR3ReversePauseBeforeYaw:
	case kR3ReversePauseBeforePitch2:
	case kR3ReversePauseBeforePitch3:
		if (ship->maneuverTimer <= 0) {
			if (ship->maneuverSubState == kR3ReversePauseBeforeYaw) {
				ship->yawCommand = (random & 1) ? -maxTurnRate : maxTurnRate;
				ship->accumYaw = 0;
			} else {
				ship->pitchCommand = -maxTurnRate;
				ship->accumPitch = 0;
			}
			ship->maneuverSubState++;
		}
		break;
	case kR3ReversePitching:
	case kR3ReversePitching2:
		if ((ship->accumPitch >> 16) >= QUARTER_TURN) {
			ship->pitchCommand = 0;
			ship->maneuverTimer = 48;	// 2f0d:2999
			ship->maneuverSubState++;
		}
		break;
	case kR3ReverseYawing:
		if ((ship->accumYaw >> 16) >= HALF_TURN) {
			ship->yawCommand = 0;
			ship->maneuverTimer = 48;	// 2f0d:2a37
			ship->maneuverSubState++;
		}
		break;
	default:
		ship->attackState = kR3AttackIdle;
		break;
	}

	return thrust;
}

// Steps of maneuver 3, held in R3::maneuverSubState. Each leg is issued on an even
// step and waited out on the odd one after it.
enum R3JinkStep {
	kR3JinkStartStraight = 0,
	kR3JinkStraight = 1,
	kR3JinkStartPitch = 2,
	kR3JinkPitching = 3,
	kR3JinkStartYaw = 4,
	kR3JinkYawing = 5,
	kR3JinkStartRoll = 6,
	kR3JinkRolling = 7
};

// Maneuver 3: run straight for a random spell or turn a quarter circle either way
// on one axis, repeating until the range opens (2f0d:2c8f, 2f0d:2da1, 2f0d:2eb3).
static int32 r3ManeuverJink(R3 *ship, uint16 random, int32 maxTurnRate, int32 maxThrust) {
	int32 thrust = THRUST_UNCHANGED;
	switch (ship->maneuverSubState) {
	case kR3JinkStartStraight:
	case kR3JinkStartPitch:
	case kR3JinkStartYaw:
	case kR3JinkStartRoll:
		if (r3ShouldBreakOff(ship)) {
			ship->attackState = kR3AttackIdle;
			return -1;
		}
		thrust = maxThrust;
		ship->pitchCommand = 0;
		ship->yawCommand = 0;
		ship->rollCommand = 0;
		if (ship->maneuverSubState == kR3JinkStartStraight) {
			ship->maneuverTimer = random & 0x3f;	// 2f0d:2bf6
		} else if (ship->maneuverSubState == kR3JinkStartPitch) {
			ship->pitchCommand = (random & 1) ? -maxTurnRate : maxTurnRate;
			ship->accumPitch = 0;
		} else if (ship->maneuverSubState == kR3JinkStartYaw) {
			ship->yawCommand = (random & 1) ? -maxTurnRate : maxTurnRate;
			ship->accumYaw = 0;
		} else {
			ship->rollCommand = (random & 1) ? -maxTurnRate : maxTurnRate;
			ship->accumRoll = 0;
		}
		ship->maneuverSubState++;
		break;
	default: {
		bool done = false;
		if (ship->maneuverSubState == kR3JinkStraight)
			done = (ship->maneuverTimer <= 0);
		else if (ship->maneuverSubState == kR3JinkPitching)
			done = ((ship->accumPitch >> 16) >= QUARTER_TURN);
		else if (ship->maneuverSubState == kR3JinkYawing)
			done = ((ship->accumYaw >> 16) >= QUARTER_TURN);
		else
			done = ((ship->accumRoll >> 16) >= QUARTER_TURN);

		if (done)	// pick another of the four legs at random
			ship->maneuverSubState = (int16)((random & 3) * 2);
		break;
	}
	}

	return thrust;
}

// 2f0d:07d3 calls the arm through the pointer the ship carries at +0x156.
void StarTrekEngine::runR3Maneuver(R3 *ship) {
	int32 maxTurnRate = r3ShipParam32(ship, kR3ParamMaxTurnRate);
	int32 maxThrust = r3ShipParam32(ship, kR3ParamMaxThrust);
	uint16 random = getRandomWord();

	int32 thrust;
	switch (ship->maneuverId) {
	case kR3ManeuverLoop:
		thrust = r3ManeuverLoop(ship, random, maxTurnRate, maxThrust);
		break;
	case kR3ManeuverReverse:
		thrust = r3ManeuverReverse(ship, random, maxTurnRate, maxThrust);
		break;
	case kR3ManeuverJink:
	default:
		thrust = r3ManeuverJink(ship, random, maxTurnRate, maxThrust);
		break;
	}

	if (thrust != THRUST_UNCHANGED)
		r3SetShipParam32(ship, kR3ParamWantThrust, thrust);
}

// FUN_2f0d_0480: locate the Enterprise, track the closing rate, fire when it is
// inside the arc.
void StarTrekEngine::updateR3ShipCombat(R3 *ship) {
	if (ship->destroyed != 0 || ship->objectType != kR3ObjectShip)
		return;

	Point3 delta = _enterpriseR3.pos - ship->pos;
	Point3 toTarget = matrixMult(ship->matrix, delta);

	int32 range = delta.getDiagonal();
	ship->closingRate = range - ship->range;
	ship->range = range;

	// A ship driven far enough off leaves the battle.
	if (ship->closingRate >= 0 && range > 12000) {	// 2f0d:06c2
		delR3(ship);
		ship->objectType = kR3ObjectNone;
		return;
	}

	// Inside its preferred range a ship commits to a maneuver; too little engine power
	// abandons it.
	int32 wantThrust = r3ShipParam32(ship, kR3ParamWantThrust);
	if (ship->thrust <= wantThrust / 4) {
		ship->attackState = kR3AttackIdle;
	} else if (ship->attackState != kR3AttackIdle) {
		runR3Maneuver(ship);
		steerR3Ship(ship);
		fireR3AtTarget(ship, toTarget, delta);
		return;
	} else if (range <= ship->preferredRange) {
		ship->attackState = kR3AttackManeuvering;
		ship->maneuverId = (int16)(getRandomWord() % 3);
		ship->maneuverSubState = 0;	// every maneuver starts at its first step
	}

	// Otherwise turn to face the target and close. The helm is only given pitch and
	// bearing, so a crippled ship still turns to face its attacker.
	// Minus the target's elevation: a positive pitch is nose down, because the turn
	// multiplies on the left (FUN_2407_0f9e, 2407:0ff1).
	int32 pitch = (range != 0) ? (r3Acos(fixed14Ratio(toTarget.y, range)) - FULL_TURN / 4) : 0;
	int32 yaw = r3Atan2(toTarget.x, toTarget.z);
	r3SetShipParam32(ship, kR3ParamWantThrust, r3ShipParam32(ship, kR3ParamMaxThrust));
	ship->pitchCommand = pitch << 16;
	ship->yawCommand = yaw << 16;
	ship->rollCommand = 0;
	steerR3Ship(ship);

	fireR3AtTarget(ship, toTarget, delta);
}

// A cloaking ship stays hidden until lined up and fires only once fully decloaked.
// Aim is rolled against the charge left in the sensors. FUN_2f0d_0480 has both
// inline: the cloak gate at 2f0d:04ba and the sensor roll at 2f0d:04d0.
void StarTrekEngine::fireR3AtTarget(R3 *ship, const Point3 &toTarget, const Point3 &delta) {
	if (ship->cloakDevice != 0) {
		ship->cloakRequested = 1;
		if (MAX<int32>(ABS(toTarget.x), ABS(toTarget.y)) < toTarget.z)
			ship->cloakRequested = 0;
		if (ship->cloakPhase != 0)
			return;
	}

	int16 sensorMax = ship->systems[kR3SystemSensors].maxCharge;
	int limit = sensorMax * 3 / 4;
	if (limit > 0 && ship->systems[kR3SystemSensors].charge < (int16)(getRandomWord() % limit))
		return;	// sensors too far gone to hold a firing solution

	fireR3Weapons(ship, toTarget, &delta);
}

// The torpedo tubes and phaser banks are separate hardpoints, so FUN_11dc_1485 fires
// a pair, subject to the charge behind each.
void StarTrekEngine::fireEnterpriseWeapons(bool torpedoes) {
	if (_enterpriseR3.weaponsArmed == 0)
		return;

	// Hardpoints 0-1 are the torpedo tubes and 2-3 the phaser banks, each fed by
	// the system at the same index from kR3SystemPortTorpedoes.
	int first = torpedoes ? 0 : 2;

	// The shots go where the cursor points: its offset from the viewscreen's
	// center at the camera's distance, turned onto the ship's axes.
	Common::Point at = _gfx->getMousePos();
	Point3 aim(at.x - _starfieldCenterX, _starfieldCenterY - at.y, _starfieldCameraDistance);
	// With a cursor key held the shot goes dead ahead.
	if (_heldCursorKey != Common::KEYCODE_INVALID)
		aim = Point3(0, 0, _starfieldCameraDistance);
	Point3 world = matrixMult(aim, _enterpriseR3.matrix);

	bool fired = false;
	for (int i = first; i < first + 2; i++)
		fired |= fireR3Weapon(&_enterpriseR3, &_enterpriseR3.weapons[i],
		                      &_enterpriseR3.systems[kR3SystemPortTorpedoes + i], &world);
	if (fired)
		_sound->playSoundEffectIndex(torpedoes ? kSfxPhotonTorpedoes : kSfxPhaser2);
}

// Each tick on the bridge the Enterprise runs its power budget, repairs and helm,
// and the viewscreen rides it, whether or not there is anyone to fight. The
// original does this in the bridge tick before the starfield is drawn (11dc:1de2),
// the camera being a copy of the ship's position and matrix (FUN_11dc_1f75).
void StarTrekEngine::updateEnterprise() {
	updateR3Power(&_enterpriseR3);
	updateR3Repairs(&_enterpriseR3);

	// Breaking up: no helm, and the camera holds on the wreck.
	if (_enterpriseR3.destroyed != 0)
		return;

	rollEnterprise(_enterpriseRollKey);

	steerR3Ship(&_enterpriseR3);
	_enterpriseR3.pos.x += _enterpriseR3.speed.x;
	_enterpriseR3.pos.y += _enterpriseR3.speed.y;
	_enterpriseR3.pos.z += _enterpriseR3.speed.z;

	// The turns drift the matrices, which are squared up every 64 ticks.
	if ((_frameIndex & 63) == 0)
		squareUpR3Matrices();

	_starfieldPosition = _enterpriseR3.pos;
	_someMatrix = _enterpriseR3.matrix;
}

// FUN_2407_1097: the first row is remade from the other two, the second from the
// third and the first, and all three are brought back to unit length.
static void squareUpMatrix(Matrix &m) {
	double v[3][3];
	for (int r = 0; r < 3; r++)
		for (int c = 0; c < 3; c++)
			v[r][c] = m[r][c].toDouble();

	for (int pass = 0; pass < 2; pass++) {
		// Row 0 from rows 1 and 2, then row 1 from rows 2 and 0.
		int out = pass, a = (pass + 1) % 3, b = (pass + 2) % 3;
		v[out][0] = v[a][1] * v[b][2] - v[a][2] * v[b][1];
		v[out][1] = v[a][2] * v[b][0] - v[a][0] * v[b][2];
		v[out][2] = v[a][0] * v[b][1] - v[a][1] * v[b][0];
	}

	for (int r = 0; r < 3; r++) {
		double len = sqrt(v[r][0] * v[r][0] + v[r][1] * v[r][1] + v[r][2] * v[r][2]);
		if (len == 0.0)	// degenerate: leaving the row alone beats zeroing it for good
			continue;
		for (int c = 0; c < 3; c++)
			m[r][c] = Fixed14(CLIP(v[r][c] / len, -1.0, 1.0));
	}
}

// FUN_1972_2acd: every ship and planet, the Enterprise included.
void StarTrekEngine::squareUpR3Matrices() {
	squareUpMatrix(_enterpriseR3.matrix);
	for (int i = 0; i < NUM_SPACE_OBJECTS; i++) {
		R3 *r3 = _r3List[i];
		if (r3 != nullptr && r3 != &_enterpriseR3 && (r3->objectType == kR3ObjectPlanet || r3->objectType == kR3ObjectShip))
			squareUpMatrix(r3->matrix);
	}
}

// FUN_2f0d_043c walks the four ship blocks at DS:0xb708, 0x1ce bytes apart.
void StarTrekEngine::updateR3Ships() {
	for (int i = 0; i < _bridgeShipCount; i++) {
		R3 *ship = &_bridgeShipR3[i];
		if (ship->objectType != kR3ObjectShip || ship->destroyed != 0)
			continue;
		updateR3Power(ship);
		updateR3Repairs(ship);
		updateR3ShipCombat(ship);
	}
}

// Shield and system strengths, performance block and the four hardpoints, in the
// order the DOS build scatters them into the ship structure. Ship classes differ
// only by this file. Returns false if the file is missing or short. The same read
// appears in FUN_2f0d_0e49 (2f0d:0ef7) and, for the Enterprise, in FUN_252f_037c.
bool StarTrekEngine::loadR3ShipData(R3 *r3, const Common::String &shapeName) {
	Common::MemoryReadStreamEndian *dsc = _resource->loadFile(shapeName + ".dsc", 0, false);
	if (dsc == nullptr)
		return false;
	// Ours: the block this reads is 270 bytes, and a short file would leave a ship
	// half loaded rather than not loaded at all.
	if (dsc->size() < 270) {
		delete dsc;
		return false;
	}

	*r3 = R3();
	r3->matrix = initMatrix();
	r3->objectType = kR3ObjectShip;

	r3->shapeId = dsc->readSint16LE();
	r3->boundRadius = dsc->readSint16LE();
	r3->scale = dsc->readSint16LE();

	for (int i = 0; i < NUM_R3_SIDES; i++) {
		r3->shields[i].fitted = dsc->readSint16LE();
		r3->shields[i].maxCharge = dsc->readSint16LE();
		r3->shields[i].charge = dsc->readSint16LE();
	}

	for (int i = 0; i < kR3NumSystems; i++) {
		r3->systems[i].fitted = dsc->readSint16LE();
		r3->systems[i].maxCharge = dsc->readSint16LE();
		r3->systems[i].charge = dsc->readSint16LE();
	}

	for (int i = 0; i < ARRAYSIZE(r3->shipParams); i++)
		r3->shipParams[i] = dsc->readSint16LE();
	r3->maxAccel = r3ShipParam32(r3, kR3ParamMaxAccel);
	r3->speedScalar = r3ShipParam32(r3, kR3ParamSpeedScalar);

	r3->preferredRange = dsc->readSint32LE();
	r3->cloakDevice = dsc->readSint16LE();

	for (int i = 0; i < 4; i++) {
		R3Weapon *weapon = &r3->weapons[i];
		weapon->nextFireFrame = dsc->readUint32LE();
		weapon->lifetime = dsc->readSint16LE();
		weapon->speed = dsc->readSint16LE();
		weapon->reload = dsc->readSint16LE();
		weapon->muzzle.x = dsc->readSint32LE();
		weapon->muzzle.y = dsc->readSint32LE();
		weapon->muzzle.z = dsc->readSint32LE();
		weapon->shapeId = dsc->readSint16LE();
	}

	delete dsc;
	return true;
}

// FUN_2f0d_0d22: ships approach the requested speed by at most maxAccel per frame;
// anything else takes it immediately.
void StarTrekEngine::setR3Velocity(R3 *r3, int32 speed) {
	if (r3->objectType == kR3ObjectShip) {
		int32 delta = speed - r3->speedScalar;
		if (delta < -r3->maxAccel)
			delta = -r3->maxAccel;
		else if (delta > r3->maxAccel)
			delta = r3->maxAccel;
		r3->speedScalar += delta;
		speed = r3->speedScalar;
	}

	int16 scalar = (int16)(speed >> 16);
	r3->speed.x = r3->matrix[2][0].multToInt(scalar);
	r3->speed.y = r3->matrix[2][1].multToInt(scalar);
	r3->speed.z = r3->matrix[2][2].multToInt(scalar);
}

// FUN_2f0d_000a: the hardpoint must be reloaded, fitted and at least half charged.
// `aim` is the direction to fire in; nullptr fires along the shooter's forward axis.
bool StarTrekEngine::fireR3Weapon(R3 *shooter, R3Weapon *weapon, R3System *bank, const Point3 *aim) {
	if (bank->charge < bank->maxCharge / 2)
		return false;
	if (_frameIndex < weapon->nextFireFrame)
		return false;
	if (bank->fitted == 0 || shooter->weaponsArmed == 0)
		return false;

	R3 *shot = nullptr;
	for (int i = 0; i < ARRAYSIZE(_r3Projectiles); i++) {
		if (_r3Projectiles[i].objectType == kR3ObjectNone) {
			shot = &_r3Projectiles[i];
			break;
		}
	}
	if (shot == nullptr)	// every slot is busy; the shot is dropped
		return false;

	*shot = R3();
	// The shot is born at the hardpoint, its muzzle offset turned onto the shooter's
	// own axes (2f0d:00c2).
	shot->pos = shooter->pos;
	shot->pos += matrixMult(weapon->muzzle, shooter->matrix);

	if (aim == nullptr) {
		shot->matrix = shooter->matrix;
	} else {
		// Only the forward row matters for a billboard, so the aim direction is
		// normalised straight into it.
		int32 length = aim->getDiagonal();
		if (length == 0)
			length = 1;
		shot->matrix[2][0] = Fixed14::fromRaw((int16)fixed14Ratio(aim->x, length));
		shot->matrix[2][1] = Fixed14::fromRaw((int16)fixed14Ratio(aim->y, length));
		shot->matrix[2][2] = Fixed14::fromRaw((int16)fixed14Ratio(aim->z, length));
	}

	shot->objectType = kR3ObjectBillboard;
	shot->shapeId = weapon->shapeId;
	shot->boundRadius = 0x3c;	// 2f0d:01b9
	shot->scale = 3;	// 2f0d:01c1

	// The shot inherits whatever the shooter was already doing, so a ship under
	// way cannot outrun its own fire.
	setR3Velocity(shot, ((int32)weapon->speed << 16) + shooter->speedScalar);

	shot->owner = shooter;
	shot->lifetime = weapon->lifetime;
	shot->damage = bank->maxCharge;
	// A beam takes its colour from the ship that fired it (2f0d:024c, 2f0d:0240,
	// 2f0d:0234); a Romulan falls through to whatever the shot already had.
	switch (shooter->shapeId) {
	case kR3ShipEnterprise:
		shot->beamColor = 0xa0;
		break;
	case kR3ShipKlingon:
		shot->beamColor = 0xb8;
		break;
	case kR3ShipOrion:
		shot->beamColor = 0xea;
		break;
	default:
		break;
	}

	weapon->nextFireFrame = _frameIndex + weapon->reload;
	addR3(shot);
	return true;
}

// The DOS build compares the larger lateral offset against the distance along the
// line of sight, so the arc is a square pyramid: 45 degrees on the axes, wider on
// the diagonals. FUN_2f0d_2f68 in the DOS build.
bool StarTrekEngine::fireR3Weapons(R3 *shooter, const Point3 &toTarget, const Point3 *aim) {
	int32 lateral = MAX<int32>(ABS(toTarget.x), ABS(toTarget.y));
	if (lateral >= toTarget.z)
		return false;

	// The first two hardpoints are torpedoes, the other two phasers, so which one
	// went off decides the sound.
	bool firedTorpedo = false, firedPhaser = false;
	for (int i = 0; i < ARRAYSIZE(shooter->weapons); i++) {
		if (!fireR3Weapon(shooter, &shooter->weapons[i], &shooter->systems[kR3SystemPortTorpedoes + i], aim))
			continue;
		if (i < 2)
			firedTorpedo = true;
		else
			firedPhaser = true;
	}

	if (firedTorpedo)
		_sound->playSoundEffectIndex(kSfxPhotonTorpedoes);
	else if (firedPhaser)
		_sound->playSoundEffectIndex(kSfxPhaser2);
	return firedTorpedo || firedPhaser;
}

// The box is axis aligned in the target's frame, with boundRadius as its half-extent.
// FUN_2f0d_09b6 in the DOS build.
bool StarTrekEngine::r3ProjectileHits(R3 *shot, R3 *ship) {
	int32 radius = ship->boundRadius;
	Point3 local = matrixMult(ship->matrix, shot->pos - ship->pos);

	return ABS(local.x) <= radius && ABS(local.y) <= radius && ABS(local.z) <= radius;
}

// FUN_2f0d_1029 takes the target's orientation and velocity so the flash travels
// with it.
void StarTrekEngine::turnR3ProjectileIntoHit(R3 *shot, R3 *ship) {
	shot->shapeId = kR3ShotHitFlash;
	shot->lifetime = 8;
	shot->boundRadius = 0x3c;
	shot->scale = 6;
	shot->matrix = ship->matrix;
	shot->speed = ship->speed;
}

// Only ships are solid, and a projectile never hits its own shooter. FUN_2f0d_02a8
// does this for the whole pool at once.
void StarTrekEngine::updateR3Projectile(R3 *shot) {
	if (shot->lifetime-- <= 0) {	// out of range
		delR3(shot);
		return;
	}

	if (shot->shapeId == kR3ShotHitFlash)	// nothing left for a flash to hit
		return;

	// The Enterprise is the camera and so is never in the drawn object list, but it
	// is still a valid target.
	for (int i = -1; i < NUM_SPACE_OBJECTS; i++) {
		R3 *ship = (i < 0) ? &_enterpriseR3 : _r3List[i];
		if (ship == nullptr || ship->objectType != kR3ObjectShip || ship == shot->owner)
			continue;
		if (!r3ProjectileHits(shot, ship))
			continue;

		// Only fire that crosses between us and them counts, which keeps the
		// enemy from shooting each other apart while manoeuvring.
		bool targetIsEnterprise = (ship == &_enterpriseR3);
		bool shooterIsEnterprise = (shot->owner == &_enterpriseR3);
		if (targetIsEnterprise != shooterIsEnterprise) {
			turnR3ProjectileIntoHit(shot, ship);
			damageR3Ship(ship, shot);
			if (!targetIsEnterprise)
				_r3LastTargetHit = ship;
			return;
		}

		delR3(shot);
		return;
	}
}

// Each row is a span of a 0-99 roll. The DOS build reaches the six tables through the
// pointer table at DS:0x1192, with the entry counts at DS:0x119e, and holds each row
// as three words (2f0d:185f); the address on each below is its own.
// Every table covers the full range, the hull taking the last 40%, or 35% astern.
// A hit from ahead spares the impulse engines; one from astern reaches nothing but
// the engines and the hull.
struct R3DamageChance {
	byte lowRoll;
	byte highRoll;
	byte system;
};

static const R3DamageChance r3DamageStarboard[] = {	// DS:0x106c
	{ 0, 19, kR3SystemStarboardWarpEngine }, { 20, 24, kR3SystemPortWarpEngine },
	{ 25, 34, kR3SystemImpulseEngines }, { 35, 39, kR3SystemBridge },
	{ 40, 49, kR3SystemSensors }, { 50, 51, kR3SystemPortPhasers },
	{ 52, 54, kR3SystemStarboardPhasers }, { 55, 56, kR3SystemPortTorpedoes },
	{ 57, 59, kR3SystemStarboardTorpedoes }, { 60, 99, kR3SystemHull }
};

static const R3DamageChance r3DamageAft[] = {	// DS:0x10a8
	{ 0, 24, kR3SystemStarboardWarpEngine }, { 25, 49, kR3SystemPortWarpEngine },
	{ 50, 64, kR3SystemImpulseEngines }, { 65, 99, kR3SystemHull }
};

static const R3DamageChance r3DamagePort[] = {	// DS:0x10c0
	{ 0, 19, kR3SystemPortWarpEngine }, { 20, 24, kR3SystemStarboardWarpEngine },
	{ 25, 34, kR3SystemImpulseEngines }, { 35, 39, kR3SystemBridge },
	{ 40, 49, kR3SystemSensors }, { 50, 51, kR3SystemStarboardPhasers },
	{ 52, 54, kR3SystemPortPhasers }, { 55, 56, kR3SystemStarboardTorpedoes },
	{ 57, 59, kR3SystemPortTorpedoes }, { 60, 99, kR3SystemHull }
};

static const R3DamageChance r3DamageForward[] = {	// DS:0x10fc
	{ 0, 9, kR3SystemPortWarpEngine }, { 10, 19, kR3SystemStarboardWarpEngine },
	{ 20, 24, kR3SystemBridge }, { 25, 39, kR3SystemSensors },
	{ 40, 44, kR3SystemStarboardPhasers }, { 45, 49, kR3SystemPortPhasers },
	{ 50, 54, kR3SystemStarboardTorpedoes }, { 55, 59, kR3SystemPortTorpedoes },
	{ 60, 99, kR3SystemHull }
};

static const R3DamageChance r3DamageUpper[] = {	// DS:0x1132
	{ 0, 19, kR3SystemPortWarpEngine }, { 20, 39, kR3SystemStarboardWarpEngine },
	{ 40, 49, kR3SystemImpulseEngines }, { 50, 54, kR3SystemBridge },
	{ 55, 56, kR3SystemStarboardTorpedoes }, { 57, 59, kR3SystemPortTorpedoes },
	{ 60, 99, kR3SystemHull }
};

static const R3DamageChance r3DamageLower[] = {	// DS:0x115c
	{ 0, 14, kR3SystemPortWarpEngine }, { 15, 29, kR3SystemStarboardWarpEngine },
	{ 30, 34, kR3SystemImpulseEngines }, { 35, 44, kR3SystemSensors },
	{ 45, 49, kR3SystemStarboardPhasers }, { 50, 54, kR3SystemPortPhasers },
	{ 55, 57, kR3SystemStarboardTorpedoes }, { 58, 59, kR3SystemPortTorpedoes },
	{ 60, 99, kR3SystemHull }
};

static const R3DamageChance *const r3DamageTables[NUM_R3_SIDES] = {
	r3DamageStarboard, r3DamageAft, r3DamagePort,
	r3DamageForward, r3DamageUpper, r3DamageLower
};

static const int r3DamageTableSizes[NUM_R3_SIDES] = {
	ARRAYSIZE(r3DamageStarboard), ARRAYSIZE(r3DamageAft), ARRAYSIZE(r3DamagePort),
	ARRAYSIZE(r3DamageForward), ARRAYSIZE(r3DamageUpper), ARRAYSIZE(r3DamageLower)
};

// FUN_2f0d_1442: which face a hit landed on, whichever axis it lies furthest along
// in ship space.
int StarTrekEngine::findR3HitSide(const Point3 &local) {
	int32 ax = ABS(local.x), ay = ABS(local.y), az = ABS(local.z);

	if (ax >= ay && ax >= az)
		return local.x < 0 ? kR3SidePort : kR3SideStarboard;
	if (ay >= ax && ay >= az)
		return local.y < 0 ? kR3SideLower : kR3SideUpper;
	return local.z < 0 ? kR3SideAft : kR3SideForward;
}

// FUN_2f0d_1807: damage the system cannot absorb carries into the hull. Returns true
// if the ship was destroyed; the DOS build is handed the table rather than the side.
bool StarTrekEngine::damageR3SystemsFromSide(R3 *ship, int side, int16 damage) {
	const R3DamageChance *table = r3DamageTables[side];
	int entries = r3DamageTableSizes[side];
	int roll = getRandomWord() % 100;

	int i = 0;
	while (i < entries && !(table[i].lowRoll <= roll && roll <= table[i].highRoll))
		i++;
	R3System *system = &ship->systems[table[i].system];
	int16 absorbed = MIN<int16>(damage, system->charge);
	system->charge -= absorbed;

	int16 leftover = damage - absorbed;
	if (leftover != 0) {
		ship->systems[kR3SystemHull].charge -= leftover;
		if (ship->systems[kR3SystemHull].charge < 1)
			return true;
	}
	return false;
}

// FUN_2f0d_12e4. A raised shield facing absorbs damage in proportion to its
// remaining charge.
void StarTrekEngine::damageR3Ship(R3 *ship, R3 *shot) {
	Point3 local = matrixMult(ship->matrix, shot->pos - ship->pos);
	int side = findR3HitSide(local);
	int16 damage = shot->damage;

	if (ship->shieldsUp != 0) {
		R3System *shield = &ship->shields[side];
		int16 held = shield->charge;

		shield->charge -= MIN<int16>(damage, held);
		if (shield->maxCharge != 0)
			damage -= (int16)((int32)damage * held / shield->maxCharge);
	}

	if (damageR3SystemsFromSide(ship, side, damage) && ship->destroyed == 0) {
		ship->destroyed = 1;
		ship->explosionFrame = -1;
		ship->cloakRequested = 0;
		ship->cloakActive = 0;

		// The Enterprise flies as the camera and is off the list; put it on so its
		// explosion plays and the game ends through the same path as any ship, with
		// the camera swung out to one side to watch: FUN_11dc_042c turns a copy of
		// her matrix by 64 of 1024 (11dc:04d0) and offsets by DS:0x013e (11dc:04e0).
		if (ship == &_enterpriseR3) {
			ship->speed = Point3_Short(0, 0, 0);
			_someMatrix = initSpeedMatrixForXZMovement(Angle(r3Radians(0x40)), ship->matrix);
			_starfieldPosition = ship->pos + matrixMult(Point3(-150, 50, -500), _someMatrix);
			if (!hasR3(ship))
				addR3(ship);
		}
	}
}

// FUN_2f0d_03f3: every billboard in the 32-slot pool at DS:0x7420 (2f0d:0421).
void StarTrekEngine::removeR3Projectiles() {
	for (int i = 0; i < ARRAYSIZE(_r3Projectiles); i++) {
		if (_r3Projectiles[i].objectType == kR3ObjectBillboard)
			delR3(&_r3Projectiles[i]);
	}
}

} // End of namespace StarTrek
