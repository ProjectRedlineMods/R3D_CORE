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
//! moved from there by the degrees left and by how fast they change, so a fast pull is caught before it gets there.
class R3D_StallGuard
{
	static const float PER_DEGREE = 0.05;	// stick per degree
	static const float PER_RATE = 0.025;	// stick per degree a second it changes
	static const float FAST = 20;			// degrees a second: closing in on the stall faster than this counts extra,
	static const float PER_FAST = 0.04;		// stick per degree a second beyond it
	static const float PUSH = -0.7;			// how far it may push against a nose that swings up too fast by itself
	static const float LEARN = 0.1;			// stick per second and degree
	static const float SLOPE_TIME = 0.08;	// s, smoothing of how fast it changes
	protected float m_fReach = -1;
	protected float m_fLastSpare = 1000;
	protected float m_fSlope;

	//! Not limiting now; what it learned stays
	void Reset()
	{
		m_fLastSpare = 1000;
		m_fSlope = 0;
	}

	//! stick -1..1, pullSign: its sign for nose up, spare: degrees it can still be pulled, startReach: first guess of the stick for that
	float Limit(float stick, int pullSign, float spare, float startReach, float timeSlice)
	{
		if (timeSlice <= 0)
			return stick;
		if (m_fReach < 0)
			m_fReach = startReach;
		if (m_fLastSpare < 999)
			m_fSlope += (Math.Clamp((spare - m_fLastSpare) / timeSlice, -120, 120) - m_fSlope) * Math.Min(timeSlice / SLOPE_TIME, 1);
		m_fLastSpare = spare;
		float pull = stick * pullSign;
		// going from push to pull, trim and stability swing the nose up with the stick already in the middle: that needs a push
		float fast = Math.Clamp(m_fSlope + FAST, -70, 0) * PER_FAST;
		float limit = Math.Clamp(m_fReach + spare * PER_DEGREE + Math.Clamp(m_fSlope, -60, 60) * PER_RATE + fast, PUSH, 1);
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
