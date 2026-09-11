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
 */

#include "startrek/console.h"
#include "startrek/startrek.h"

namespace StarTrek {

// The DOS build paces the bridge and the flight loops by the BIOS tick (INT 1Ah).
static const double kTickMillis = 1000 / 18.206;
// One refresh of a 60 Hz display.
static const int kRefreshMillis = 17;

void StarTrekEngine::pollEvents(bool queueEvents) {
	Common::Event event;
	TrekEvent trekEvent;
	while (_eventMan->pollEvent(event)) {
		trekEvent.mouse = event.mouse;
		trekEvent.kbd = event.kbd;

		switch (event.type) {
		case Common::EVENT_QUIT:
			_system->quit();
			break;

		case Common::EVENT_MOUSEMOVE:
			if (queueEvents) {
				trekEvent.type = TREKEVENT_MOUSEMOVE;
				addEventToQueue(trekEvent);
			}

			// Clamp the bridge cursor before the present below, so it is never drawn
			// past the viewscreen edge and then snapped back.
			if (_confineBridgeCursor)
				confineBridgeCursor();

			// WORKAROUND: this improves the responsiveness of the mouse. The bridge
			// presents every tick, and with vsync a present blocks until the next
			// refresh, so there the cursor is only presented while a refresh still
			// fits before the tick is due.
			if (_gameMode != GAMEMODE_BRIDGE) {
				_system->updateScreen();
				_system->delayMillis(10);
			} else if (_system->getMillis() + kRefreshMillis < _frameStartMillis + kTickMillis) {
				_system->updateScreen();
			}
			break;

		case Common::EVENT_LBUTTONDOWN:
			if (queueEvents) {
				trekEvent.type = TREKEVENT_LBUTTONDOWN;
				addEventToQueue(trekEvent);
			}
			break;

		case Common::EVENT_RBUTTONDOWN:
			if (queueEvents) {
				trekEvent.type = TREKEVENT_RBUTTONDOWN;
				addEventToQueue(trekEvent);
			}
			break;

		case Common::EVENT_KEYDOWN:
			trackCursorKey(event);
			trackRollKey(event);
			if (queueEvents) {
				trekEvent.type = TREKEVENT_KEYDOWN;
				addEventToQueue(trekEvent);
			}
			break;

		case Common::EVENT_KEYUP:
			trackCursorKey(event);
			trackRollKey(event);
			break;

		default:
			break;
		}
	}
}

// One direction per key of the cursor cluster, as 18a9:09f2 records it.
static bool cursorKeyDirection(Common::KeyCode key, int &dx, int &dy) {
	switch (key) {
	case Common::KEYCODE_KP7: case Common::KEYCODE_HOME:     dx = -1; dy = -1; break;
	case Common::KEYCODE_KP8: case Common::KEYCODE_UP:       dx =  0; dy = -1; break;
	case Common::KEYCODE_KP9: case Common::KEYCODE_PAGEUP:   dx =  1; dy = -1; break;
	case Common::KEYCODE_KP4: case Common::KEYCODE_LEFT:     dx = -1; dy =  0; break;
	case Common::KEYCODE_KP5:                                 dx =  0; dy =  0; break;
	case Common::KEYCODE_KP6: case Common::KEYCODE_RIGHT:    dx =  1; dy =  0; break;
	case Common::KEYCODE_KP1: case Common::KEYCODE_END:      dx = -1; dy =  1; break;
	case Common::KEYCODE_KP2: case Common::KEYCODE_DOWN:     dx =  0; dy =  1; break;
	case Common::KEYCODE_KP3: case Common::KEYCODE_PAGEDOWN: dx =  1; dy =  1; break;
	default:
		return false;
	}
	return true;
}

// The cursor arm of the int 9 handler at 18a9:09f2: 18a9:0a54 latches the held
// scancode, 18a9:0a36 drops it on release, and both raise a changed flag.
void StarTrekEngine::trackCursorKey(const Common::Event &event) {
	int dx, dy;
	if (event.kbdRepeat || !cursorKeyDirection(event.kbd.keycode, dx, dy))
		return;

	if (event.type == Common::EVENT_KEYDOWN) {
		if (_heldCursorKey != event.kbd.keycode) {
			_heldCursorKey = event.kbd.keycode;
			_heldCursorKeyChanged = true;
		}
	} else if (_heldCursorKey == event.kbd.keycode) {
		_heldCursorKey = Common::KEYCODE_INVALID;
		_heldCursorKeyChanged = true;
	}
}

// Ins and Del roll while held (11dc:0588, 18a9:0a72), and KP5 lets go.
void StarTrekEngine::trackRollKey(const Common::Event &event) {
	if (event.kbdRepeat)
		return;

	int direction;
	switch (event.kbd.keycode) {
	case Common::KEYCODE_INSERT:
	case Common::KEYCODE_KP0:
		direction = 1;
		break;
	case Common::KEYCODE_DELETE:
	case Common::KEYCODE_KP_PERIOD:
		direction = -1;
		break;
	case Common::KEYCODE_KP5:
		if (event.type == Common::EVENT_KEYDOWN)
			_enterpriseRollKey = 0;
		return;
	default:
		return;
	}

	if (event.type == Common::EVENT_KEYDOWN)
		_enterpriseRollKey = direction;
	else if (_enterpriseRollKey == direction)
		_enterpriseRollKey = 0;
}

// Flying, a held cursor key puts the cursor at the viewscreen's edge in that
// direction and releasing it centres it. Elsewhere, with the keyboard driving
// the mouse, the cursor moves once a tick by a step that grows the longer the
// key is held. FUN_18a9_0599 in the DOS build, called once per tick here.
void StarTrekEngine::moveMouseFromKeyboard() {
	int dx = 0, dy = 0;
	bool held = cursorKeyDirection(_heldCursorKey, dx, dy);

	if (_mouseControllingShip) {
		if (!held && !_heldCursorKeyChanged)
			return;
		_heldCursorKeyChanged = false;
		int centerX = (_starfieldRect.left + _starfieldRect.right) / 2;
		int centerY = (_starfieldRect.top + _starfieldRect.bottom) / 2;
		int quarterW = (_starfieldRect.right - _starfieldRect.left) / 4;
		int quarterH = (_starfieldRect.bottom - _starfieldRect.top) / 4;
		_gfx->warpMouse(centerX + 2 * dx * quarterW, centerY + 2 * dy * quarterH);
		return;
	}

	if (!held || !_keyboardControlsMouse)
		return;

	int step;
	if (_heldCursorKeyChanged) {
		_heldCursorKeyChanged = false;
		_heldCursorKeyTick = _clockTicks;
		step = 1;
	} else if (_clockTicks > _heldCursorKeyTick + 64) {
		step = 128;
	} else {
		int quarters = (_clockTicks - _heldCursorKeyTick) / 4;
		step = (quarters + 1) / 2 * quarters;
	}

	Common::Point at = _gfx->getMousePos();
	at.x = CLIP<int16>(at.x + dx * step, 0, SCREEN_WIDTH - 1);
	at.y = CLIP<int16>(at.y + dy * step, 0, SCREEN_HEIGHT - 1);
	_gfx->warpMouse(at.x, at.y);
}

void StarTrekEngine::waitForNextTick(bool queueEvents) {
	pollEvents(queueEvents);

	uint nextFrame = _frameStartMillis + kTickMillis;
	uint millis = _system->getMillis();

	if (millis < nextFrame)
		_system->delayMillis(nextFrame - millis);

	_clockTicks++;
	_frameStartMillis = nextFrame;

	if (queueEvents) {
		TrekEvent tickEvent;
		tickEvent.type = TREKEVENT_TICK;
		tickEvent.tick = _clockTicks;
		addEventToQueue(tickEvent);
	}
}

void StarTrekEngine::initializeEventsAndMouse() {
	_mouseMoveEventInQueue = false;
	_tickEventInQueue = false;
	_frameStartMillis = _system->getMillis();

	// The DOS build brings up its input device here (18a9:001c). For a mouse that is
	// INT 33h: reset the driver, set its ranges to 0..639 and 0..199, warp to x =
	// 639 and read the position back (18a9:04e3 to 18a9:0548). Getting 639 back
	// means the driver works in a 640-wide space, and DS:0xde0a then halves every x
	// read from it (18a9:0944) and doubles every x written to it (18a9:09b8);
	// anything else clears the flag as a 320-wide space. A joystick goes through
	// 3a22:0414 instead. ScummVM's backend supersedes all of this and reports
	// positions in screen coordinates.
}

bool StarTrekEngine::getNextEvent(TrekEvent *e, bool poll) {
	while (poll && _eventQueue.empty()) {
		pollEvents(true);

		// Check for tick event
		uint nextFrame = _frameStartMillis + kTickMillis;
		uint millis = _system->getMillis();

		if (millis >= nextFrame) {
			_clockTicks++;
			_frameStartMillis = millis;
			moveMouseFromKeyboard();

			TrekEvent tickEvent;
			tickEvent.type = TREKEVENT_TICK;
			tickEvent.tick = _clockTicks;
			addEventToQueue(tickEvent);
		}

		if (!_eventQueue.empty())
			break;

		// Still no events; wait a 60th of a second before checking for events again
		int delay = 1000 / 60;
		millis = _system->getMillis();
		if (millis + delay > nextFrame)
			delay = nextFrame - millis;
		if (delay > 0)
			_system->delayMillis(delay);
	}

	if (_eventQueue.empty())
		return false;
	*e = _eventQueue.front();
	return true;
}

void StarTrekEngine::removeNextEvent() {
	if (_eventQueue.empty())
		return;

	const TrekEvent &e = _eventQueue.front();

	if (e.type == TREKEVENT_MOUSEMOVE)
		_mouseMoveEventInQueue = false;
	if (e.type == TREKEVENT_TICK)
		_tickEventInQueue = false;

	_eventQueue.pop_front();
}

bool StarTrekEngine::popNextEvent(TrekEvent *e, bool poll) {
	if (!getNextEvent(e, poll))
		return false;

	removeNextEvent();
	return true;
}

void StarTrekEngine::addEventToQueue(const TrekEvent &e) {
	if (e.type == TREKEVENT_MOUSEMOVE && _mouseMoveEventInQueue) {
		// Only allow one mouse move event at once
		for (Common::List<TrekEvent>::iterator i = _eventQueue.begin(); i != _eventQueue.end(); ++i) {
			if (i->type == TREKEVENT_MOUSEMOVE) {
				*i = e;
				return;
			}
		}

		error("Couldn't find mouse move event in eventQueue");
	}

	if (e.type == TREKEVENT_TICK) {
		// Only allow one tick event at once
		if (_tickEventInQueue)
			return;
		_tickEventInQueue = true;
	}

	if (e.type == TREKEVENT_MOUSEMOVE)
		_mouseMoveEventInQueue = true;

	assert(_eventQueue.size() < 0x40);
	_eventQueue.push_back(e);
}

} // End of namespace StarTrek
