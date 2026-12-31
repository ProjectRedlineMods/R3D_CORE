//! One axis of the stick for players without one. Keys push it over gradually, a tap is a small correction, and let go it
//! eases back to the trimmed position. The mouse moves it and it stays there until a key on that axis takes over.
//! A joystick or a gamepad stick is passed on as it is.
class R3D_VirtualStick
{
	static const float START_SHARE = 0.5;		// a press starts at this share of the speed ...
	static const float START_TIME = 0.35;		// s ... and is at full speed after this long, so taps stay small
	static const float MOUSE_STEP = 0.1;		// stick travel per unit of mouse movement (the input config scales the mouse)
	static const float EASE_END = 0.15;			// per second: the last bit of the way back

	float m_fKeys;			// what the action reads: -1, 0 or 1 from keys, anything between from a stick
	float m_fMouse;			// where the mouse holds the stick
	bool m_bAnalog;			// a real stick moves it
	protected float m_fStick;	// where the keys have it
	protected float m_fLastKeys;
	protected float m_fHeld;	// s the key has been down
	protected float m_fFullTime;
	protected float m_fBackTime;

	//! fullTime: s from the centre to full with a key held; backTime: time constant of the way back, s
	void R3D_VirtualStick(float fullTime, float backTime)
	{
		m_fFullTime = fullTime;
		m_fBackTime = backTime;
	}

	void Reset()
	{
		m_fKeys = 0;
		m_fMouse = 0;
		m_fStick = 0;
		m_fLastKeys = 0;
		m_fHeld = 0;
	}

	void MoveMouse(float movement)
	{
		m_fMouse = Math.Clamp(m_fMouse + movement * MOUSE_STEP, -1, 1);
	}

	//! analogDevice: the last input came from a gamepad or a joystick. Returns the stick, -1..1
	float Update(bool analogDevice, float timeSlice)
	{
		// a joystick player also touches the mouse and the keys: a value between the ends only comes from a real stick,
		// a jump between the centre and an end from a key
		float size = Math.AbsFloat(m_fKeys);
		if (analogDevice || (size > 0.001 && size < 0.999))
			m_bAnalog = true;
		else if (Math.AbsFloat(m_fKeys - m_fLastKeys) > 0.95)
			m_bAnalog = false;
		m_fLastKeys = m_fKeys;
		if (m_bAnalog)
		{
			m_fStick = m_fKeys;
			m_fHeld = 0;
			return Math.Clamp(m_fStick + m_fMouse, -1, 1);
		}

		if (m_fKeys == 0)
			m_fHeld = 0;
		else
			m_fHeld += timeSlice;
		if (m_fKeys == 0 || m_fKeys * m_fStick < 0)
		{
			// back to the centre: quickly at first, then gently
			float size0 = Math.AbsFloat(m_fStick);
			float left = size0 / (1 + timeSlice / m_fBackTime) - EASE_END * timeSlice;
			if (left <= 0)
				m_fStick = 0;
			else
				m_fStick *= left / size0;
		}
		if (m_fKeys != 0)
		{
			float speed = START_SHARE + (1 - START_SHARE) * Math.Min(m_fHeld / START_TIME, 1);
			m_fStick = Math.Clamp(m_fStick + m_fKeys * speed * timeSlice / m_fFullTime, -1, 1);
			// the keys have the stick now
			m_fMouse /= 1 + timeSlice / m_fBackTime;
		}
		return Math.Clamp(m_fStick + m_fMouse, -1, 1);
	}
}

//! Keeps the pull of a stick short of the wing's stall and of the g limit. How far back the stick may go is learned in flight (m_fReach) and
//! moved from there by the degrees left and by how fast they go, so a fast pull is caught before it gets there. How fast they go comes from
//! the turn rate of the aircraft: taken from the degrees themselves it is late and jumps with each roll key, and at high speed the stick
//! then swings between the ends with the key held.
class R3D_StallGuard
{
	static const float PER_DEGREE = 0.03;	// stick per degree
	static const float PER_RATE = 0.022;	// stick per degree a second
	static const float FAST = 25;			// degrees a second: turning towards the stall faster than this counts extra,
	static const float FAST_WING = 20;		// the same for the wing that goes down in a roll, from the degrees left
	static const float PER_FAST = 0.04;		// stick per degree a second beyond either
	static const float AHEAD = 0.3;			// s: where the wing will be this much later; past the limit there,
	static const float PER_PAST = 0.05;		// stick per degree past it, and again for each degree past it now
	static const float PUSH = -0.7;			// how far it may push against a nose that swings up too fast by itself
	static const float LEARN = 0.12;		// stick per second and degree
	static const float RATE_TIME = 0.04;	// s, smoothing of the turn rate
	static const float WING_TIME = 0.08;	// s, smoothing of how fast the degrees left change
	static const float SHARE_TIME = 0.3;	// s, smoothing of the share of the wing the g limit leaves
	static const float ROLL_MOST = 7;		// degrees
	static const float ROLL_TIME = 2;		// s, how slowly the degrees kept free for a roll are given back
	protected float m_fReach = -1;
	protected float m_fLastSpare = 1000;
	protected float m_fRate;
	protected float m_fWingRate;
	protected float m_fEase = 1;
	protected float m_fLoadShare = 1;
	protected float m_fRollHeld;

	//! For high speed, call before Limit. ease: the same stick turns the aircraft quicker there, so how fast the degrees go counts only this
	//! share, 0..1. loadShare: how much of the wing's lift the g limit allows, 0..1; the stick goes that much less far back.
	//! Both from R3D_StallWarningComponent
	void SetSpeed(float ease, float loadShare, float timeSlice)
	{
		m_fEase = ease;
		m_fLoadShare += (loadShare - m_fLoadShare) * Math.Min(timeSlice / SHARE_TIME, 1);
	}

	//! A roll takes degrees from the wing that goes down, and gives them back when the key is let go: with roll keys tapped in a turn the
	//! stick would go back and forth with them. So they stay taken for a while. rollCost: degrees the roll takes now. Returns the
	//! degrees to keep free on top of it
	float HoldRoll(float rollCost, float timeSlice)
	{
		rollCost = Math.Min(rollCost, ROLL_MOST);
		m_fRollHeld = Math.Max(m_fRollHeld / (1 + timeSlice / ROLL_TIME), rollCost);
		return m_fRollHeld - rollCost;
	}

	//! Not limiting now; what it learned stays
	void Reset()
	{
		m_fLastSpare = 1000;
		m_fRate = 0;
		m_fWingRate = 0;
		m_fRollHeld = 0;
	}

	//! stick -1..1, pullSign: its sign for nose up, spare: degrees it can still be pulled, spareRate: how fast the turn of the aircraft
	//! changes them, degrees a second, startReach: first guess of the stick for the limit
	float Limit(float stick, int pullSign, float spare, float spareRate, float startReach, float timeSlice)
	{
		if (timeSlice <= 0)
			return stick;
		if (m_fReach < 0)
			m_fReach = startReach;
		m_fRate += (Math.Clamp(spareRate, -120, 120) - m_fRate) * Math.Min(timeSlice / RATE_TIME, 1);
		if (m_fLastSpare < 999)
			m_fWingRate += (Math.Clamp((spare - m_fLastSpare) / timeSlice, -120, 120) - m_fWingRate) * Math.Min(timeSlice / WING_TIME, 1);
		m_fLastSpare = spare;
		float pull = stick * pullSign;
		float limit = m_fReach * m_fLoadShare + spare * PER_DEGREE + Math.Clamp(m_fRate, -60, 60) * PER_RATE * m_fEase;
		// going from push to pull, trim and stability swing the nose up with the stick already in the middle: that needs a push
		limit += (Math.Clamp(m_fRate + FAST, -70, 0) + Math.Clamp(m_fWingRate + FAST_WING, -70, 0)) * PER_FAST * m_fEase * m_fEase;
		limit += (Math.Min(spare + Math.Min(m_fRate, 0) * AHEAD * m_fEase, 0) + Math.Min(spare, 0)) * PER_PAST;
		limit = Math.Clamp(limit, PUSH, 1);
		if (pull <= limit)
		{
			if (spare < 0 && pull > 0)
				m_fReach = Math.Max(m_fReach + spare * LEARN * timeSlice, 0.1);
			return stick;
		}
		if (pull > 0)
			m_fReach = Math.Clamp(m_fReach + Math.Clamp(spare * LEARN, -0.6, 0.25) * timeSlice, 0.1, 1);
		return limit * pullSign;
	}
}
